#pragma once
#include <set>
#include <uxtheme.h>
#pragma comment(lib,"uxtheme.lib")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

inline int CALLBACK collectTypeface(const LOGFONTW *lf,const TEXTMETRICW*,DWORD kind,LPARAM ctx)
{
    if((kind&TRUETYPE_FONTTYPE) && lf->lfFaceName[0]!=L'@' && lf->lfCharSet!=SYMBOL_CHARSET)
        reinterpret_cast<std::set<W>*>(ctx)->insert(lf->lfFaceName);
    return 1;
}
inline void drawScene(HDC dc,int width,const Style &s)
{
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(26.f,127.f);
    int w=width-52,h=117;
    GraphicsPath frame;
    REAL right=(REAL)w-20;
    frame.AddArc(0.f,0.f,20.f,20.f,180.f,90.f);
    frame.AddArc(right,0.f,20.f,20.f,270.f,90.f);
    frame.AddArc(right,97.f,20.f,20.f,0.f,90.f);
    frame.AddArc(0.f,97.f,20.f,20.f,90.f,90.f);
    frame.CloseFigure();
    g.SetClip(&frame);
    LinearGradientBrush sky(Point(0,0),Point(0,h),Color(18,29,62),Color(83,180,185));
    g.FillPath(&sky,&frame);
    for(int i=0;i<105;++i)
    {
        SolidBrush star(Color(85+(i*41)%165,225,251,255));
        int d=i%11==0?2:1;
        g.FillEllipse(&star,(i*167+15)%w,(i*i*11+29*i+5)%76,d,d);
    }
    for(int i=0;i<3;i++)
    {
        SolidBrush aurora(Color(25,58,253,223));
        PointF points[7]={{0.f,72.f},{w*.12f,18.f},{w*.19f,91.f},{w*.36f,32.f},{w*.59f,-18.f},{w*.72f,53.f},{float(w),4.f}};
        Pen ribbon(&aurora,13.f+i*10);
        g.DrawCurve(&ribbon,points,7);
    }
    SolidBrush moon(Color(230,239,251,249));
    g.FillEllipse(&moon,w-127,20,26,26);
    for(int j=0;j<3;++j)
    {
        SolidBrush range(j==0?Color(44,85,115):j==1?Color(22,56,81):Color(10,32,51));
        std::vector<Point> pts{{0,h}};
        for(int x=0;x<w+18;x+=17)
            pts.push_back(Point(x,int(72+16*j+11*sin(x*.025+j*3)+6*sin(x*.064)+5*sin(x*.135+j))));
        pts.push_back({w+18,h});g.FillPolygon(&range,pts.data(),(int)pts.size());
    }
    FontFamily family(s.face.c_str());
    int step=lineHeight(s);
    g.TranslateTransform(0,(h-step)/2.f-4);
    paintRow(g,{L"Uma janela para o mundo.",0,100,0,1},s,true,w,step+8,step,family);
}
inline bool confirmSlowMode(HWND owner)
{
    TASKDIALOG_BUTTON buttons[]={{IDYES,L"Continuar com a CPU"},{IDCANCEL,L"Cancelar"}};
    TASKDIALOGCONFIG cfg{sizeof(cfg)};
    cfg.hwndParent=owner;
    cfg.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW|TDF_ALLOW_DIALOG_CANCELLATION;
    cfg.pszWindowTitle=L"WinterTranslate";
    cfg.pszMainIcon=TD_WARNING_ICON;
    cfg.pszMainInstruction=L"Sem GPU dedicada · as legendas podem atrasar";
    cfg.pszContent=L"O Windows não detectou uma placa de vídeo dedicada. O reconhecimento será feito pelo processador (CPU).\n\nAs legendas podem demorar mais para aparecer, perder trechos da fala e aumentar o uso do processador.\n\nSe você tem uma GPU dedicada, cancele e confira o driver e o Gerenciador de Dispositivos antes de iniciar.";
    cfg.pButtons=buttons;cfg.cButtons=2;cfg.nDefaultButton=IDCANCEL;cfg.cxWidth=340;
    int chosen=IDCANCEL;
    return SUCCEEDED(TaskDialogIndirect(&cfg,&chosen,nullptr,nullptr)) && chosen==IDYES;
}
