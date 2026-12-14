#pragma once
#include <compressapi.h>
#include <winhttp.h>
#include "../models.hpp"
#include "convert.hpp"
#pragma comment(lib,"cabinet.lib")
#pragma comment(lib,"winhttp.lib")
struct Web {
    HINTERNET handle;
    ~Web(){if(handle)WinHttpCloseHandle(handle);}
};
inline void meter(Progress &ui,uint64_t done,uint64_t total)
{
    if(ui.dialog){
        if(ui.dialog->HasUserCancelled()) throw DWORD(ERROR_CANCELLED);
        ui.dialog->SetProgress64(done,total);
    }
}
inline void fetch(const Variant &v,const fs::path &path,Progress &ui)
{
    std::wstring url=std::wstring(L"/main/whisper/models/")+v.hash+L"/"+v.key+L".pt";
    Web client{WinHttpOpen(L"WinterTranslate Setup",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    require(client.handle!=nullptr);
    WinHttpSetTimeouts(client.handle,15000,15000,30000,60000);
    Web server{WinHttpConnect(client.handle,L"openaipublic.azureedge.net",INTERNET_DEFAULT_HTTPS_PORT,0)};
    require(server.handle!=nullptr);
    Web req{WinHttpOpenRequest(server.handle,L"GET",url.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
    require(req.handle!=nullptr);
    require(WinHttpSendRequest(req.handle,nullptr,0,nullptr,0,0,0) && WinHttpReceiveResponse(req.handle,nullptr));
    DWORD code=0,bytes=sizeof(code);
    require(WinHttpQueryHeaders(req.handle,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&bytes,nullptr) && code==200);
    DWORD len=0;bytes=sizeof(len);
    WinHttpQueryHeaders(req.handle,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&len,&bytes,nullptr);
    uint64_t expected=len?len:uint64_t(v.installedMB)*500000;
    std::ofstream out(path,std::ios::binary);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    std::vector<char> buf(256*1024);
    uint64_t total=0;
    for(;;){
        DWORD n=0;
        require(WinHttpReadData(req.handle,buf.data(),(DWORD)buf.size(),&n));
        if(!n)break;
        out.write(buf.data(),n); total+=n;
        require(total<3500000000ull);
        meter(ui,total,expected);
    }
    out.close();
}
inline void authenticate(const fs::path &path,const Variant &v,Progress &ui)
{
    Digest digest;digest.begin();
    std::ifstream in(path,std::ios::binary);
    in.exceptions(std::ios::badbit|std::ios::failbit);
    auto size=fs::file_size(path);
    std::vector<BYTE> buf(1024*1024);
    for(uint64_t left=size;left;){
        auto n=(ULONG)std::min<uint64_t>(buf.size(),left);
        in.read((char*)buf.data(),n);
        require(!BCryptHashData(digest.hash,buf.data(),n,0));
        left-=n;meter(ui,size-left,size);
    }
    BYTE hash[32];require(!BCryptFinishHash(digest.hash,hash,32,0));
    std::wstring hex;
    for(BYTE b:hash){
        const wchar_t *digits=L"0123456789abcdef";
        hex+=digits[b>>4];hex+=digits[b&15];
    }
    require(hex==v.hash);
}
inline void materialize(const fs::path &stage,const fs::path &pt,const Variant &v,Progress &ui)
{
    auto kit=stage/L"kit.bin";
    std::ifstream in(kit,std::ios::binary);
    in.exceptions(std::ios::badbit|std::ios::failbit);
    uint32_t size;
    in.read((char*)&size,4);
    require(size<20000000);
    std::vector<char> raw(size), packed(fs::file_size(kit)-4);
    in.read(packed.data(),packed.size());
    DECOMPRESSOR_HANDLE codec{};
    require(CreateDecompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&codec));
    SIZE_T written=0;
    BOOL ok=Decompress(codec,packed.data(),packed.size(),raw.data(),raw.size(),&written);
    CloseDecompressor(codec);
    require(ok && written==size);
    size_t offset=0;
    auto take=[&](){
        require(offset+4<=size);
        unsigned n=Checkpoint::integer(raw.data()+offset);offset+=4;
        require(offset+n<=size);
        std::string part(raw.data()+offset,n);offset+=n;
        return part;
    };
    auto standard=take(),large=take();
    auto dir=stage/L"models"/v.key;
    fs::create_directories(dir);
    std::ofstream vocab(dir/L"vocab.bin",std::ios::binary);
    vocab.exceptions(std::ios::badbit|std::ios::failbit);
    vocab<<(v.enc==3?large:standard);
    vocab.close();
    while(offset<size){
        auto key=take(),graph=take();
        if(std::wstring(key.begin(),key.end())!=v.key)continue;
        auto templatePath=stage/L"graph.bin";
        std::ofstream dest(templatePath,std::ios::binary);
        dest.exceptions(std::ios::badbit|std::ios::failbit);
        dest<<graph;dest.close();
        convert(pt,dir,templatePath,[&](int done,int total){meter(ui,done,total);});
        return;
    }
    require(false);
}
