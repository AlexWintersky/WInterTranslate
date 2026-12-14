"""ONNX opset 10 graph templates. Weights are inserted only at installation."""
import math, struct
from pathlib import Path
import numpy as np

MODELS = {"tiny":(384,4,4,80),"base":(512,6,6,80),"small":(768,12,12,80),
          "medium":(1024,24,24,80),"large-v3-turbo":(1280,32,4,128),"large-v3":(1280,32,32,128)}
def u(n): return struct.pack('<I',n)
def v(n):
    data=bytearray()
    while n>127:
        data.append((n&127)|128)
        n>>=7
    data.append(n)
    return bytes(data)
def num(k,n): return v(k<<3)+v(n)
def start(k,n): return v(k*8+2)+v(n)
def field(k,b):
    if isinstance(b,str): b=b.encode()
    return start(k,len(b))+b
def info(name,dims,dtype=1):
    shape=b''.join(field(1,num(1,n)) for n in dims)
    return field(1,name)+field(2,field(1,num(1,dtype)+field(2,shape)))
def attr(name,x):
    if isinstance(x,list): return field(1,name)+num(20,7)+b''.join(num(8,i) for i in x)
    return field(1,name)+num(20,2)+num(3,x)
def tensor(name,shape,dtype=1):
    return b''.join(num(1,d) for d in shape)+num(2,dtype)+field(8,name)
def block(b): return u(len(b))+b

class Graph:
    def __init__(self,name,d):
        self.name,self.d,self.heads=name,d,d//64
        self.data=bytearray(field(2,name))
        self.weights={}
        self.i=0
    def input(self,name,shape,dtype=1):
        self.data+=field(11,info(name,shape,dtype))
        return name
    def tag(self):
        self.i+=1
        return str(self.i)
    def const(self,val,dtype=1):
        name=self.tag()
        arr=np.asarray(val,dtype='<f4' if dtype==1 else '<i8')
        self.data+=field(5,tensor(name,arr.shape,dtype)+field(9,arr.tobytes()))
        return name
    def weight(self,name,dims,transpose=False):
        key=name+('.T' if transpose else '')
        self.weights[key]=(name,dims,transpose)
        return key
    def op(self,kind,*args,outputs=None,**attrs):
        out=outputs or [self.tag()]
        node=b''.join(field(1,x) for x in args)+b''.join(field(2,x) for x in out)+field(4,kind)
        node+=b''.join(field(5,attr(k,a)) for k,a in attrs.items())
        self.data+=field(1,node)
        return out[0]
    def shape(self,x,dims):return self.op('Reshape',x,self.const(dims,7))
    def scale(self,x,k):return self.op('Mul',x,self.const([k]))
    def linear(self,x,p,di=None,do=None,bias=True):
        di,do=di or self.d,do or self.d
        y=self.op('MatMul',x,self.weight(p+'.weight',[di,do],True))
        return self.op('Add',y,self.weight(p+'.bias',[do])) if bias else y
    def norm(self,x,p):
        mean=lambda a:self.op('ReduceMean',a,axes=[2],keepdims=1)
        y=self.op('Sub',x,mean(x))
        var=mean(self.op('Mul',y,y))
        z=self.op('Div',y,self.op('Sqrt',self.op('Add',var,self.const([1e-5]))))
        return self.op('Add',self.op('Mul',z,self.weight(p+'.weight',[self.d])),self.weight(p+'.bias',[self.d]))
    def gelu(self,x):
        return self.scale(self.op('Mul',x,self.op('Add',self.op('Erf',self.scale(x,1/math.sqrt(2))),self.const([1]))),.5)
    def head(self,x,n):
        return self.op('Transpose',self.shape(x,[1,n,self.heads,64]),perm=[0,2,1,3])
    def attention(self,x,p,n,kv=None,mask=None):
        y=self.norm(x,p+'_ln')
        q=self.head(self.linear(y,p+'.query'),n)
        k,b=kv or (self.head(self.linear(y,p+'.key',bias=False),n),self.head(self.linear(y,p+'.value'),n))
        a=self.scale(self.op('MatMul',q,self.op('Transpose',k,perm=[0,1,3,2])),.125)
        if mask:a=self.op('Add',a,mask)
        a=self.op('MatMul',self.op('Softmax',a,axis=3),b)
        a=self.shape(self.op('Transpose',a,perm=[0,2,1,3]),[1,n,self.d])
        return self.op('Add',x,self.linear(a,p+'.out'))
    def mlp(self,x,p):
        a=self.linear(self.norm(x,p+'.mlp_ln'),p+'.mlp.0',do=4*self.d)
        return self.op('Add',x,self.linear(self.gelu(a),p+'.mlp.2',di=4*self.d))
    def finish(self,x,name,dims):
        self.op('Identity',x,outputs=[name])
        self.data+=field(12,info(name,dims))
        length=len(self.data)
        instructions=[]
        for key,(param,shape,tr) in self.weights.items():
            n=4*math.prod(shape)
            head=tensor(key,shape)+start(9,n)
            head=start(5,len(head)+n)+head
            length+=len(head)+n
            instructions.append(block(head)+block(param.encode())+u(n)+u(shape[0] if tr else 0))
        assert length < 2**31
        header=num(1,5)+field(8,num(2,10))+field(2,'WinterTranslate')+start(7,length)+self.data
        return block(self.name.encode())+block(header)+u(len(instructions))+b''.join(instructions)

def features(g,mel):
    x=g.input('pcm',[1,1,480240])
    x=g.shape(x,[1,1,1,480240])
    k=np.arange(201)[:,None]*np.arange(400)[None,:]*(-2*math.pi/400.)
    basis=(np.concatenate([np.cos(k),np.sin(k)])*np.hanning(401)[:-1]).reshape(402,1,1,400)
    x=g.op('Conv',x,g.const(basis),kernel_shape=[1,400],strides=[1,160])
    x=g.shape(x,[1,402,3000])
    g.op('Split',x,outputs=['re','im'],axis=1,split=[201,201])
    spec=g.op('MatMul',g.const(mel),g.op('Add',g.op('Mul','re','re'),g.op('Mul','im','im')))
    log=g.scale(g.op('Log',g.op('Max',spec,g.const([1e-10]))),1/math.log(10))
    peak=g.op('ReduceMax',g.shape(log,[1,240000 if len(mel)==80 else 384000]),axes=[1],keepdims=1)
    x=g.scale(g.op('Add',g.op('Max',log,g.op('Sub',g.shape(peak,[1,1,1]),g.const([8]))),g.const([4])),.25)
    for i,stride in [(1,1),(2,2)]:
        c=len(mel) if i==1 else g.d
        name='encoder.conv'+str(i)
        x=g.op('Conv',g.shape(x,[1,c,1,3000]),g.weight(name+'.weight',[g.d,c,1,3]),
               g.weight(name+'.bias',[g.d]),kernel_shape=[1,3],pads=[0,1,0,1],strides=[1,stride])
        x=g.shape(g.gelu(x),[1,g.d,3000//stride])
    return g.op('Add',g.op('Transpose',x,perm=[0,2,1]),g.weight('encoder.positional_embedding',[1500,g.d]))

def template(key,filters):
    d,ne,nd,m=MODELS[key]
    vocab=51865 if m==80 else 51866
    result=[]
    for i in range(0,ne,12):
        g=Graph('audio'+str(i//12),d)
        x=features(g,filters['mel_'+str(m)]) if not i else g.input('hidden',[1,1500,d])
        for j in range(i,min(i+12,ne)):
            p=f'encoder.blocks.{j}'
            x=g.mlp(g.attention(x,p+'.attn',1500),p)
        if i+12>=ne:x=g.norm(x,'encoder.ln_post')
        result.append(g.finish(x,'encoded',[1,1500,d]))
    for i in range(0,nd,12):
        layers=range(i,min(i+12,nd))
        g=Graph('memory'+str(i//12),d)
        x=g.input('encoded',[1,1500,d])
        kv=[]
        for j in layers:
            for name in ['key','value']:
                kv.append(g.head(g.linear(x,f'decoder.blocks.{j}.cross_attn.'+name,bias=name=='value'),1500))
        dims=[len(kv),g.heads,1500,64]
        result.append(g.finish(g.op('Concat',*kv,axis=0),'memory',dims))
        g=Graph('text'+str(i//12),d)
        if i==0:
            ids=g.input('ids',[1,40],6)
            x=g.op('Add',g.op('Gather',g.weight('decoder.token_embedding.weight',[vocab,d]),ids,axis=0),
                   g.weight('decoder.positional_embedding',[40,d]))
        else:x=g.input('hidden',[1,40,d])
        g.input('memory',dims)
        names=['kv'+str(k) for k in range(len(kv))]
        g.op('Split','memory',outputs=names,axis=0,split=[1]*len(names))
        mask=g.const(np.triu(np.full((40,40),-10000.),1))
        for j in layers:
            p=f'decoder.blocks.{j}'
            x=g.attention(x,p+'.attn',40,mask=mask)
            x=g.attention(x,p+'.cross_attn',40,kv=names[(j-i)*2:(j-i)*2+2])
            x=g.mlp(x,p)
        if i+12>=nd:
            x=g.op('MatMul',g.input('position',[1,1,40]),g.norm(x,'decoder.ln'))
            x=g.op('MatMul',x,g.weight('decoder.token_embedding.weight',[d,vocab],True))
            result.append(g.finish(x,'logits',[1,1,vocab]))
        else: result.append(g.finish(x,'decoded',[1,40,d]))
    return u(len(result))+b''.join(result)

