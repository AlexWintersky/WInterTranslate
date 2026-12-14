#include "../common.hpp"
#include "../overlay.hpp"
#include "../captions.hpp"
#include <cassert>
#include <iostream>
int main()
{
    GdiplusStartupInput init;
    ULONG_PTR token;
    if (GdiplusStartup(&token,&init,nullptr)!=Ok) return 1;
    CaptionFlow f;
    f.screen={0,0,1920,1080};
    f.limit=2;
    Style style;
    std::vector<VisibleRow> lines;
    auto at=[&](ULONGLONG t){lines.clear();f.tick(t,style,lines);};
    f.enqueue(L"First",false);
    at(0);
    f.enqueue(L" line",true);
    at(120);
    assert(lines.size()==1 && lines[0].text==L"First line");
    f.enqueue(L"Next",true);
    at(300);
    at(410);
    assert(lines.size()==2 && lines[1].slot>0 && lines[1].slot<1);
    at(550);
    assert(lines[1].slot==1 && lines[0].opacity==100);
    f.enqueue(L"Third",true);
    at(4119);
    assert(lines[1].opacity==100 && lines[0].text==L"Next");
    at(4380);
    assert(lines[1].opacity==50 && lines[0].opacity>50);
    at(4640);
    assert(lines.size()==2 && lines[0].text==L"Third" && lines[1].text==L"Next");
    at(4820);
    assert(lines.size()==1);
    at(9160);
    assert(lines.empty());
    f.reset();
    f.screen={0,0,400,480};
    f.enqueue(L"Testing long phrases with automatic wrapping and fading",true);
    for(int t=0;t<25000;t+=20) {
        at(t);
        assert(lines.size()<=2);
        for(auto &line:lines) assert(fitsLine(line.text,style,trackWidth(style,f.screen)));
    }
    assert(lines.empty() && f.pending.empty());
    GdiplusShutdown(token);
    std::cout<<"Caption tests passed\n";
}
