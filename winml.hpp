#pragma once
#include "hardware.hpp"
#include "models.hpp"
#include <array>
#include <winrt/Windows.Foundation.Collections.h>
struct Speech
{
    using Emit=void(*)(void*,const char*);
    int spoken=std::clamp(number(L"Spoken",0),0,16);
    Hardware hw;
    std::vector<ml::LearningModelSession> enc,kv,dec;
    int eot,sot,translate,transcribe,noTime,silence,languages;
    std::vector<std::string> vocab;
    explicit Speech(Hardware selected=Hardware{}) : hw(std::move(selected))
    {
        auto chosen=setting(L"Whisper",L"small");
        const Variant *variant=nullptr;
        for(auto &v:variants)if(chosen==v.key)variant=&v;
        if(!variant) throw std::runtime_error("Modelo desconhecido");
        auto dir=base()/L"models"/chosen;
        auto device=hw.device();
        auto load=[&](const W &file){
            auto m=ml::LearningModel::LoadFromFilePath((dir/file).wstring());
            return ml::LearningModelSession(m,device);
        };
        for(unsigned i=0;i<variant->enc;i++) enc.push_back(load(L"audio"+std::to_wstring(i)+L".onnx"));
        for(unsigned i=0;i<variant->dec;i++){
            kv.push_back(load(L"memory"+std::to_wstring(i)+L".onnx"));
            dec.push_back(load(L"text"+std::to_wstring(i)+L".onnx"));
        }
        std::ifstream f(dir/L"vocab.bin",std::ios::binary);
        f.exceptions(std::ios::failbit|std::ios::badbit);
        auto next=[&](){int n;f.read((char*)&n,4);return n;};
        eot=next();sot=next();translate=next();transcribe=next();noTime=next();silence=next();languages=next();
        if(eot!=50257 || sot!=50258 || (languages!=99 && languages!=100)) throw std::runtime_error("Modelo incompatível");
        for (int i=0;i<eot;++i)
        {
            int len=next();
            if(len<0||len>4096) throw std::runtime_error("Vocabulário inválido");
            std::string s(len,0);
            f.read(s.data(),len);
            vocab.push_back(std::move(s));
        }
    }
    W infer(const std::vector<float>& audio,bool english,Emit emit=nullptr,void *context=nullptr)
    {
        std::vector<float> pcm(480240);
        std::copy_n(audio.begin(),std::min<size_t>(480000,audio.size()),pcm.begin()+200);
        for(int i=1;i<=200;++i) pcm[200-i]=pcm[200+i];
        winrt::Windows::Foundation::Collections::PropertySet props;
        if(hw.gpu) props.Insert(L"DisableTensorCpuSync",winrt::box_value(true));
        auto forward=[&](const ml::LearningModelSession &session,const wchar_t* in,const ml::TensorFloat &x,const wchar_t* out){
            ml::LearningModelBinding binding(session);
            binding.Bind(in,x);
            auto y=ml::TensorFloat::Create();
            binding.Bind(out,y,props);
            session.Evaluate(binding,L"encoder");
            return y;
        };
        auto x=ml::TensorFloat::CreateFromArray({1,1,480240},pcm);
        for(size_t i=0;i<enc.size();++i)x=forward(enc[i],i?L"hidden":L"pcm",x,L"encoded");
        std::vector<ml::LearningModelBinding> bindings;
        for(size_t i=0;i<dec.size();++i){
            bindings.emplace_back(dec[i]);
            bindings.back().Bind(L"memory",forward(kv[i],L"encoded",x,L"memory"));
        }
        std::array<int32_t,40> ids{sot};
        std::vector<float> scores(51865+languages-99);
        auto logits=[&](int length){
            std::array<float,40> select{};
            select[length-1]=1;
            bindings.front().Bind(L"ids",ml::TensorInt32Bit::CreateFromArray({1,40},ids));
            for(size_t i=0;i+1<dec.size();++i){
                auto hidden=ml::TensorFloat::Create();
                bindings[i].Bind(L"decoded",hidden,props);
                dec[i].Evaluate(bindings[i],L"decoder");
                bindings[i+1].Bind(L"hidden",hidden);
            }
            bindings.back().Bind(L"position",ml::TensorFloat::CreateFromArray({1,1,40},select));
            auto output=dec.back().Evaluate(bindings.back(),L"text").Outputs().Lookup(L"logits").as<ml::TensorFloat>();
            auto data=output.GetAsVectorView();
            if(data.GetMany(0,scores)!=scores.size()) throw std::runtime_error("Dimensões inválidas");
        };
        logits(1);
        float peak=*std::max_element(scores.begin(),scores.end());
        double sum=0;
        for(float s:scores) sum+=std::exp(s-peak);
        if(std::exp(scores[silence]-peak)>0.68*sum) return {};
        ids[1]=spoken ? sot+spoken : int(std::max_element(scores.begin()+sot+1,scores.begin()+sot+1+languages)-scores.begin());
        ids[2]=english && ids[1]!=sot+1 ? translate : transcribe;
        ids[3]=noTime;
        size_t sent=0;
        std::string result;
        for(int pos=4;pos<40;++pos)
        {
            logits(pos);
            int word=int(std::max_element(scores.begin(),scores.begin()+eot+1)-scores.begin());
            if(word==eot || (pos>=8 && std::all_of(ids.begin()+pos-4,ids.begin()+pos,[&](int i){return i==word;}))) break;
            ids[pos]=word;
            result+=vocab[word];
            auto cut=result.find_last_of(" \n");
            if(emit && cut!=std::string::npos && cut>sent)
            {
                emit(context,result.substr(sent,cut-sent).c_str());
                sent=cut;
            }
        }
        if(emit && sent<result.size()) emit(context,result.c_str()+sent);
        return utf(result);
    }
};
