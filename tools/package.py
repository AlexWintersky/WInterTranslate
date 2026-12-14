"""Build the Windows bootstrap installer. No Whisper weights are embedded."""
from pathlib import Path
import ctypes as c
from ctypes import wintypes as w
import hashlib,shutil,struct,subprocess
import numpy as np
from graphs import MODELS,template,block,u
ROOT=Path(__file__).resolve().parents[1]
stage=ROOT/'build'/'public'
dist=ROOT/'dist'
dist.mkdir(exist_ok=True)
kit=ROOT/'build'/'kit.bin'

def compress(data):
    cab=c.WinDLL("cabinet",use_last_error=True)
    handle=w.HANDLE()
    if not cab.CreateCompressor(5,None,c.byref(handle)):raise c.WinError()
    try:
        dest=c.create_string_buffer(len(data)*2)
        n=c.c_size_t()
        if not cab.Compress(handle,data,c.c_size_t(len(data)),dest,c.c_size_t(len(dest)),c.byref(n)):
            raise c.WinError(c.get_last_error())
        return u(len(data))+dest.raw[:n.value]
    finally:cab.CloseCompressor(handle)

def build_kit():
    import whisper
    from whisper.tokenizer import get_tokenizer
    filters=np.load(Path(whisper.__file__).parent/'assets/mel_filters.npz')
    data=bytearray()
    for count in [99,100]:
        tok=get_tokenizer(True,num_languages=count)
        vocab=struct.pack('<7i',tok.eot,tok.sot,tok.translate,tok.transcribe,tok.no_timestamps,tok.no_speech,count)
        data+=block(vocab+b''.join(block(tok.encoding.decode_single_token_bytes(i)) for i in range(tok.eot)))
    for key in MODELS:
        data+=block(key.encode())+block(template(key,filters))
    kit.write_bytes(compress(bytes(data)))

def digest(path):
    h=hashlib.sha256()
    with path.open("rb") as f:
        for part in iter(lambda:f.read(2**20),b""):h.update(part)
    return h

build_kit()
files=[stage/"WinterTranslate.exe",ROOT/"notices/Whisper-LICENSE.txt",ROOT/"notices/LEIA-ME.txt",ROOT/"notices/Silero-LICENSE.txt",ROOT/"assets/speech-filter.onnx",kit]
with (ROOT/"build/payload.h").open("w",encoding="ascii") as out:
    out.write("static const Asset assets[]={\n")
    for path in files:
        sha=",".join(map(str,digest(path).digest()))
        out.write('{L"%s",%d,{%s}},\n'%(('assets/' if path.suffix=='.onnx' else '')+path.name,path.stat().st_size,sha))
    out.write("};\n")
subprocess.run(["cl","/nologo","/utf-8","/std:c++17","/EHsc","/MT","/O2","/DUNICODE","/D_UNICODE",
                "/Ibuild","tools/setup.cpp","/Fo:build/setup.obj","/link","build/product.res",
                "/MANIFEST:EMBED","/SUBSYSTEM:WINDOWS","/OUT:build/setup.exe"],cwd=ROOT,check=True)
output=dist/"WinterTranslate-Setup-x64.exe"
with output.with_suffix(".tmp").open("wb") as out:
    for path in [ROOT/"build/setup.exe",*files]:
        with path.open("rb") as f:shutil.copyfileobj(f,out)
output.with_suffix(".tmp").replace(output)
checksum=digest(output).hexdigest()
(dist/"SHA256SUMS.txt").write_text(checksum+"  "+output.name+"\n",encoding="ascii")
print(output,output.stat().st_size,checksum)
