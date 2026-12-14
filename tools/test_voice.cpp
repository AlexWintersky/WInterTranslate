#include "../common.hpp"
#include "../voice.hpp"
#include <iostream>
#include <random>
#include <cmath>
int main(int argc,char**argv)
{
    try {
        winrt::init_apartment();
        Hardware hw;
        VoiceFilter gate(2,hw);
        if(argc<2)return 2;
        std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
        if(!in)return 2;
        std::vector<float> speech(size_t(in.tellg())/4);
        in.seekg(0);in.read((char*)speech.data(),speech.size()*4);
        std::vector<float> music(speech.size()),noise(speech.size()),mix(speech),zero(speech.size());
        std::mt19937 engine(41);
        std::normal_distribution<float> n(0,.04f);
        for(size_t i=0;i<speech.size();i++){
            double t=i/16000.,beat=fmod(t,.25);
            int notes[]={220,330,440,554,660,440,330,277};
            double phase=6.283185307*notes[(i/4000)%8]*beat;
            noise[i]=n(engine);
            music[i]=float(.115*exp(-beat*7)*(sin(phase)+.55*sin(phase*1.5)+.2*sin(phase*2))+.06*sin(t*691.15));
            mix[i]+=music[i]*.38f;
        }
        auto test=[&](const char* name,std::vector<float> data,bool expected){
            gate.last=0;gate.state.fill(0);gate.context.fill(0);
            auto t=GetTickCount64();
            bool pass=gate.accept(data);
            std::cout<<name<<" "<<pass<<" "<<GetTickCount64()-t<<" ms"<<std::endl;
            return pass==expected;
        };
        bool ok=test("silence",zero,false);
        ok&=test("noise",noise,false);
        ok&=test("instrumental",music,false);
        ok&=test("speech",speech,true);
        ok&=test("mixed",mix,true);
        return ok?0:1;
    } catch(winrt::hresult_error &e){std::cerr<<bytes(e.message().c_str());return 2;}
}
