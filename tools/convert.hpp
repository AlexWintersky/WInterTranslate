#pragma once
#include <DirectXPackedVector.h>
#include <map>
#include <functional>
#include <cstring>
// Only the SHA-256 pinned, uncompressed PyTorch archives listed in models.hpp
// may reach this parser. No pickle interpreter or executable model code is used.
struct Checkpoint
{
    struct Chunk { uint64_t offset; uint32_t size; };
    std::map<std::string,Chunk> records;
    std::ifstream file;
    std::string meta,root;
    static unsigned integer(const char* src, int len=4){
        unsigned n=0;std::memcpy(&n,src,len);return n;
    }
    std::string bytes(uint64_t at,size_t n){
        file.seekg(at);
        std::string s(n,'\0');
        file.read(s.data(),n);
        return s;
    }
    explicit Checkpoint(const fs::path &path):file(path,std::ios::binary)
    {
        file.exceptions(std::ios::failbit|std::ios::badbit);
        auto end=bytes(fs::file_size(path)-22,22);
        require(integer(end.data())==0x06054b50);
        uint64_t pos=integer(end.data()+16);
        for(unsigned i=0;i<integer(end.data()+10,2);++i){
            auto header=bytes(pos,46);auto p=header.data();
            require(integer(p)==0x02014b50 && integer(p+10,2)==0);
            unsigned n=integer(p+28,2);
            auto name=bytes(pos+46,n);
            uint64_t start=integer(p+42);
            auto local=bytes(start,30);
            require(integer(local.data())==0x04034b50);
            start+=30+integer(local.data()+26,2)+integer(local.data()+28,2);
            records[name]={start,integer(p+24)};
            if(name.size()>=8 && name.substr(name.size()-8)=="data.pkl"){
                meta=bytes(start,integer(p+24));
                root=name.substr(0,name.size()-8)+"data/";
            }
            pos+=46+n+integer(p+30,2)+integer(p+32,2);
        }
        require(!meta.empty());
    }
    void tensor(std::ostream &out,const std::string &key,unsigned n,unsigned cols)
    {
        auto p=meta.find(key);
        require(p!=std::string::npos);
        auto begin=p+key.size();
        std::string id;
        for(size_t i=begin;i<std::min(begin+230,meta.size()-10);++i){
            if(meta[i]!='X') continue;
            unsigned len=integer(meta.data()+i+1);
            if(len==0||len>5) continue;
            auto candidate=meta.substr(i+5,len);
            if(candidate.find_first_not_of("0123456789")==std::string::npos){ id=candidate;break; }
        }
        require(!id.empty());
        auto rec=records.at(root+id);
        unsigned count=n/4;
        unsigned storage=key=="decoder.positional_embedding" ? count/40*448 : count;
        require(rec.size==storage*2 || rec.size==storage*4);
        std::vector<float> data(count);
        file.seekg(rec.offset);
        if(rec.size==storage*4) file.read((char*)data.data(),n);
        else{
            std::vector<uint16_t> half(count);
            file.read((char*)half.data(),count*2);
            DirectX::PackedVector::XMConvertHalfToFloatStream(data.data(),4,half.data(),2,count);
        }
        // The original checkpoints store many linear layers in column-major order.
        if(cols){
            auto shape=meta.find(std::string("QK\0",3),begin);
            require(shape!=std::string::npos && shape-begin<250);
            auto stride=meta.find(char(0x86),shape+3);
            require(stride!=std::string::npos && stride-shape<18);
            ++stride;
            if(meta[stride]=='q')stride+=2;
            else if(meta[stride]=='r')stride+=5;
            if(meta[stride]=='K' && meta[stride+1]==1)cols=0;
        }
        if(!cols){out.write((char*)data.data(),n);return;}
        unsigned rows=count/cols;
        std::vector<float> tile(32ull*rows);
        for(unsigned c=0;c<cols;c+=32){
            unsigned len=std::min(32u,cols-c);
            for(unsigned r=0;r<rows;++r)
                for(unsigned j=0;j<len;++j) tile[j*rows+r]=data[r*cols+c+j];
            out.write((char*)tile.data(),len*rows*4);
        }
    }
};
inline void convert(const fs::path &pt,const fs::path &dir,const fs::path &graph,
                    std::function<void(int,int)> progress)
{
    Checkpoint model(pt);
    std::ifstream in(graph,std::ios::binary);
    in.exceptions(std::ios::failbit|std::ios::badbit);
    auto number=[&](){unsigned n;in.read((char*)&n,4);return n;};
    auto block=[&](){
        auto len=number();require(len<3000000);
        std::string blob(len,0);in.read(blob.data(),blob.size());return blob;
    };
    auto count=number();
    fs::create_directories(dir);
    for(unsigned i=0;i<count;++i){
        auto name=block();
        require(name.find_first_not_of("audiomerytxt0123456789")==std::string::npos);
        std::ofstream out(dir/(name+".onnx"),std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out<<block();
        unsigned fields=number();
        for(unsigned k=0;k<fields;++k){
            if(k%8==0)progress(i*1000+1000*k/fields,count*1000);
            out<<block();
            auto key=block(); auto n=number(); auto cols=number();
            model.tensor(out,key,n,cols);
        }
        out.close();
    }
    progress(count,count);
}
