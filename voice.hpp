#pragma once
#include "hardware.hpp"
#include <array>
#include <winrt/Windows.Foundation.Collections.h>
struct VoiceFilter
{
    ml::LearningModelSession session{nullptr};
    std::array<float,256> state{};
    std::array<float,64> context{};
    ULONGLONG last=0;
    int strength;
    explicit VoiceFilter(int level,const Hardware &hw):strength(level)
    {
        if(!strength) return;
        auto path=base()/L"assets"/L"speech-filter.onnx";
        auto model=ml::LearningModel::LoadFromFilePath(path.wstring());
        session=ml::LearningModelSession(model,hw.device());
    }
    float frame(const float* samples,int n)
    {
        std::array<float,704> x{};
        std::copy(context.begin(),context.end(),x.begin());
        std::copy_n(samples,n,x.begin()+64);
        std::copy_n(x.begin()+512,64,context.begin());
        for(int j=0;j<128;++j)x[576+j]=x[574-j];
        ml::LearningModelBinding bind(session);
        bind.Bind(L"audio",ml::TensorFloat::CreateFromArray({1,1,1,704},x));
        bind.Bind(L"state",ml::TensorFloat::CreateFromArray({1,256},state));
        auto output=session.Evaluate(bind,L"vad").Outputs().Lookup(L"result").as<ml::TensorFloat>();
        std::array<float,257> result{};
        if(output.GetAsVectorView().GetMany(0,result)!=257)throw std::runtime_error("Filtro de voz inválido");
        std::copy_n(result.begin(),256,state.begin());
        return result.back();
    }
    bool accept(std::vector<float>& samples)
    {
        if(!strength)return true;
        if(GetTickCount64()-last>3500){state.fill(0);context.fill(0);}
        float threshold=strength==1 ? .38f : strength==2 ? .60f : .80f;
        int needed=strength==1 ? 3 : strength==2 ? 6 : 9;
        float peak=0;
        int size=(int)samples.size(), first=size, end=0, consecutive=0, longest=0;
        for(int pos=0;pos<size;pos+=512){
            float p=frame(samples.data()+pos,std::min(512,size-pos));
            peak=std::max(peak,p);
            if(p>=threshold){
                first=std::min(first,pos);
                end=pos+512;
                longest=std::max(longest,++consecutive);
            }else if(p<threshold-.14f) consecutive=0;
        }
        last=GetTickCount64();
        if(longest<needed && !(strength==2 && longest>=4 && peak>.96f))return false;
        // Retain consonants and soft word endings adjacent to detected speech.
        samples.resize(std::min(size,end+3840));
        samples.erase(samples.begin(),samples.begin()+std::max(0,first-3840));
        return true;
    }
};
