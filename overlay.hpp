#pragma once
#include <gdiplus.h>
using namespace Gdiplus;
struct Display
{
    RECT bounds;
    W name;
};
inline BOOL CALLBACK collectDisplay(HMONITOR h, HDC, LPRECT, LPARAM p)
{
    MONITORINFOEX info{};
    info.cbSize = sizeof(info);
    GetMonitorInfo(h, &info);
    ((std::vector<Display> *)p)->push_back({info.rcMonitor, info.szDevice});
    return TRUE;
}
inline std::vector<Display> displays()
{
    std::vector<Display> result;
    EnumDisplayMonitors(nullptr, nullptr, collectDisplay, (LPARAM)&result);
    return result;
}
struct Style
{
    int size = 38, stroke = 2, ink = 100, edge = 95, back = 36, x = 50, y = 86, width = 82;
    COLORREF fg = RGB(255, 255, 255), outline = 0, bg = RGB(8, 16, 22);
    W monitor, face=L"Segoe UI";
    COLORREF shadow=0;
    int weight=1, italic=0, shade=70, distance=3, blur=3, radius=8, spacing=0, align=1;
    int fontStyle(const FontFamily &family) const
    {
        int wanted=(weight?FontStyleBold:0)|(italic?FontStyleItalic:0);
        for(int f:{wanted,weight?1:0,0,1,2,3}) if(family.IsStyleAvailable(f)) return f;
        return 0;
    }
    void read()
    {
        size = number(L"Size", 38);
        stroke = number(L"Stroke", 2);
        ink = number(L"Ink", 100);
        edge = number(L"Edge", 95);
        back = number(L"Back", 36);
        x = number(L"X", 50);
        y = number(L"Y", 86);
        width = number(L"Width", 82);
        fg = number(L"Foreground", 0xffffff);
        outline = number(L"Outline", 0);
        bg = number(L"Background", RGB(8, 16, 22));
        weight = std::clamp(number(L"Bold",1),0,1);
        italic = std::clamp(number(L"Italic",0),0,1);
        shadow = std::clamp(number(L"Shadow",0),0,16777215);
        shade = std::clamp(number(L"ShadowOpacity",70),0,100);
        distance = std::clamp(number(L"ShadowDistance",3),0,16);
        blur = std::clamp(number(L"ShadowBlur",3),0,12);
        radius = std::clamp(number(L"Radius",8),0,40);
        spacing = std::clamp(number(L"LineGap",0),0,40);
        align = std::clamp(number(L"Align",1),0,2);
        face = setting(L"Font",L"Segoe UI");
        monitor = setting(L"Monitor");
    }
    void write()
    {
        save(L"Size", size);
        save(L"Stroke", stroke);
        save(L"Ink", ink);
        save(L"Edge", edge);
        save(L"Back", back);
        save(L"X", x);
        save(L"Y", y);
        save(L"Width", width);
        save(L"Foreground", (int)fg);
        save(L"Outline", (int)outline);
        save(L"Background", (int)bg);
        save(L"Bold",weight);
        save(L"Italic",italic);
        save(L"Shadow",(int)shadow);
        save(L"ShadowOpacity",shade);
        save(L"ShadowDistance",distance);
        save(L"ShadowBlur",blur);
        save(L"Radius",radius);
        save(L"LineGap",spacing);
        save(L"Align",align);
        save(L"Font",face);
        save(L"Monitor", monitor);
    }
};
inline Color rgba(COLORREF c, int alpha)
{
    return Color(BYTE(std::clamp(alpha, 0, 100) * 255 / 100), GetRValue(c), GetGValue(c), GetBValue(c));
}
struct VisibleRow
{
    W text;
    float slot;
    int opacity;
    size_t prior;
    float reveal;
};
inline RECT screenBounds(const Style &s)
{
    auto screens = displays();
    for (const auto &d : screens)
        if (d.name == s.monitor) return d.bounds;
    return screens.empty() ? RECT{0,0,1280,720} : screens.front().bounds;
}
inline int lineHeight(const Style &s) { return (int)ceil(s.size * 1.38) + 2*s.stroke + s.spacing + (s.shade ? s.distance : 0); }
inline int trackWidth(const Style &s, RECT r)
{
    return std::max(160, int(r.right-r.left)*std::clamp(s.width,25,100)/100);
}
inline bool fitsLine(const W &words, const Style &s, int width)
{
    FontFamily family(s.face.c_str());
    GraphicsPath path;
    path.AddString(words.c_str(), -1, &family, s.fontStyle(family), (REAL)s.size, PointF(0,0), StringFormat::GenericTypographic());
    RectF bounds;
    path.GetBounds(&bounds);
    return bounds.Width <= width - 28 - 2*s.stroke;
}
inline void paintRow(Graphics &g,const VisibleRow &line,const Style &s,bool down,int w,int h,int step,FontFamily &family)
{

    GraphicsPath path;
    path.AddString(line.text.c_str(), -1, &family, s.fontStyle(family), (REAL)s.size, PointF(0,0), StringFormat::GenericTypographic());
    RectF bounds;
    path.GetBounds(&bounds);
    auto alpha = [&](int v){return (v*line.opacity+50)/100;};
    float center = down ? 4+step*(line.slot+0.5f) : h-4-step*(line.slot+0.5f);
    float scale = std::min(1.f,(w-24.f-2*s.stroke)/std::max(1.f,bounds.Width));
    float full = scale*bounds.Width;
    float width = full;
    if (line.prior && line.reveal<1)
    {
        GraphicsPath prefix;
        prefix.AddString(line.text.c_str(),(int)line.prior,&family,s.fontStyle(family),(REAL)s.size,PointF(0,0),StringFormat::GenericTypographic());
        RectF box;
        prefix.GetBounds(&box);
        width = box.Width + (full-box.Width)*line.reveal;

    }
    float margin=12.f+s.stroke;
    float cx=s.align==0 ? margin+width/2 : s.align==2 ? w-margin-width/2 : w*0.5f;
    float top=center-s.size*0.66f-(s.shade?s.distance/2.f:0);
    Matrix shift(scale,0,0,1,cx-scale*bounds.X-width/2,top);

    path.Transform(&shift);
    SolidBrush bg(rgba(s.bg,alpha(s.back))), ink(rgba(s.fg,alpha(s.ink)));
    width += 22+2*s.stroke;
    float height=step-s.spacing-1.f;
    float X=cx-width/2, Y=center-height/2;
    float d=std::min({2.f*s.radius,height,width});
    if(d>0){
        GraphicsPath box;
        box.AddArc(X,Y,d,d,180,90); box.AddArc(X+width-d,Y,d,d,270,90);
        box.AddArc(X+width-d,Y+height-d,d,d,0,90); box.AddArc(X,Y+height-d,d,d,90,90);
        box.CloseFigure();g.FillPath(&bg,&box);
    } else g.FillRectangle(&bg,X,Y,width,height);
    if (width < full+22+2*s.stroke) g.SetClip(RectF(0,0,cx+width/2-11,(float)h));
    if (s.shade)
    {
        auto state=g.Save();
        g.TranslateTransform(float(s.distance),float(s.distance));
        for(int i=s.blur;i>0;--i)
        {
            Pen soft(rgba(s.shadow,alpha(std::max(1,s.shade/(s.blur+2)))),float(2*(s.stroke+i)));
            soft.SetLineJoin(LineJoinRound);g.DrawPath(&soft,&path);
        }
        SolidBrush shade(rgba(s.shadow,alpha(s.shade)));
        g.FillPath(&shade,&path);
        g.Restore(state);
    }
    if (s.stroke)
    {
        Pen pen(rgba(s.outline,alpha(s.edge)),(REAL)s.stroke*2);
        pen.SetLineJoin(LineJoinRound);
        g.DrawPath(&pen,&path);
    }
    g.FillPath(&ink,&path);
    g.ResetClip();

}
inline bool drawRows(HWND window, const std::vector<VisibleRow> &rows, const Style &s, bool down, RECT r)
{
    int sw = r.right-r.left, sh = r.bottom-r.top, w = trackWidth(s,r);
    int step = lineHeight(s);
    float extent = 0;
    for (auto &line : rows) extent = std::max(extent, line.slot);
    int h = std::min(sh, int(ceil((extent+1)*step))+8);
    FontFamily family(s.face.c_str());
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void *pixels = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bmp)
    {
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        return false;
    }
    auto old = SelectObject(mem, bmp);
    {
        Bitmap image(w, h, w * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
        Graphics g(&image);
        g.Clear(Color(0, 0, 0, 0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        for (const auto &line : rows) paintRow(g,line,s,down,w,h,step,family);
    }
    POINT pt{r.left + std::clamp((sw * s.x / 100) - w / 2, 0, std::max(0, sw - w)),
             r.top + std::clamp(sh * s.y / 100 - (down ? step / 2 + 4 : h - step / 2 - 4), 0, std::max(0, sh - h))},
        src{};
    SIZE size{w, h};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    BOOL drawn = UpdateLayeredWindow(window, screen, &pt, &size, mem, &src, 0, &blend, ULW_ALPHA);
    if (drawn) drawn = SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return drawn != FALSE;
}
