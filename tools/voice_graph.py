from pathlib import Path
import numpy as np
import sys
from graphs import Graph,field,num
def parts(b):
 i=0
 def var():
  nonlocal i
  n=0;shift=0
  while 1:
   x=b[i];i+=1;n|=(x&127)<<shift;shift+=7
   if x<128:return n
 while i<len(b):
  tag=var();t=tag&7
  if t==0:val=var()
  else:
   size=var() if t==2 else {1:8,5:4}[t]
   val=b[i:i+size];i+=size
  yield tag>>3,val
def get(b,k):return [v for key,v in parts(b) if key==k]
raw=Path(sys.argv[1]).read_bytes()
g=get(raw,7)[0]
# Silero VAD v6, fixed-size frame graph for Windows ML (opset 10).
# Input includes 64 samples of context and 128 reflected samples on the right.
weights={get(t,8)[0].decode():np.frombuffer(get(t,9)[0],dtype='<f4').reshape(get(t,1)) for t in get(g,5)[:14]}
g=Graph('vad',128)
op=g.op
x=g.input('audio',[1,1,1,704])
x=op('Conv',x,g.const(weights['encoder.feature_extractor.forward_basis_buffer'].reshape(258,1,1,256)),kernel_shape=[1,256],strides=[1,128])
op('Split',x,axis=1,split=[129,129],outputs=['real','imag'])
x=op('Sqrt',op('Add',op('Mul','real','real'),op('Mul','imag','imag')))
for i,stride in enumerate([1,2,2,1]):
    prefix=f'encoder.conv_layers.{i}.'
    x=op('Relu',op('Conv',x,g.const(weights[prefix+'weight'][:,:,None,:]),g.const(weights[prefix+'bias']),
         kernel_shape=[1,3],pads=[0,1,0,1],strides=[1,stride]))
x=g.shape(x,[1,128])
state=g.input('state',[1,256])
op('Split',state,axis=1,split=[128,128],outputs=['h','c'])
combined=np.concatenate([weights['onnx::LSTM_209'][0].T,weights['onnx::LSTM_210'][0].T],axis=0)
gates=op('Add',op('MatMul',op('Concat',x,'h',axis=1),g.const(combined)),g.const(weights['onnx::LSTM_211'].reshape(2,512).sum(0)))
op('Split',gates,axis=1,split=[128]*4,outputs=['i','o','f','z'])
c=op('Add',op('Mul',op('Sigmoid','f'),'c'),op('Mul',op('Sigmoid','i'),op('Tanh','z')))
h=op('Mul',op('Sigmoid','o'),op('Tanh',c))
p=op('Sigmoid',op('Add',op('MatMul',op('Relu',h),g.const(weights['decoder.conv1d.weight'].reshape(128,1))),g.const(weights['decoder.conv1d.bias'])))
g.op('Concat',h,c,p,axis=1,outputs=['result'])
from graphs import info
g.data+=field(12,info('result',[1,257]))
Path('assets/speech-filter.onnx').write_bytes(num(1,5)+field(8,num(2,10))+field(7,g.data))
