#include <array>
#include "common.hpp"
#include "overlay.hpp"
#include "captions.hpp"
#include "worker.hpp"
#include "routing.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include "studio.hpp"
#include <dwmapi.h>
#include <dxgi.h>
#pragma comment(lib, "dxgi.lib")
enum
{
    Device = 101,
    Target,
    Model,
    Monitor,
    Hot,
    TextColor,
    EdgeColor,
    BackColor,
    Accent,
    Preview,
    Apply,
    Toggle,
    Refresh,
    FontPixels,
    Stroke,
    Ink,
    Edge,
    Back,
    Xpos,
    Ypos,
    Width,
    InputDevice,
    ListenMode,
    DetectOutput, Lines, Hold, MinAudio, MaxAudio, Silence, Down, Spoken, Page, RhythmTab, FontTab, EffectsTab, ScreenTab, Drag, Face, Align, Bold, Italic, ShadowColor, Shade, Offset, Blur, Radius, Gap, Filter, LastControl
};
struct Field
{
    int id;
    const wchar_t *name;
    int low, high;
    int Style::*member;
};
Field fields[] = {
    {FontPixels, L"Tamanho (px)", 14, 100, &Style::size},    {Stroke, L"Contorno (px)", 0, 10, &Style::stroke},
    {Ink, L"Opacidade do texto (%)", 0, 100, &Style::ink},   {Edge, L"Opacidade do contorno (%)", 0, 100, &Style::edge},
    {Back, L"Opacidade do fundo (%)", 0, 100, &Style::back}, {Width, L"Largura da legenda (%)", 25, 100, &Style::width},
    {Xpos, L"Posição horizontal (%)", 0, 100, &Style::x},    {Ypos, L"Posição vertical (%)", 0, 100, &Style::y},
    {Shade,L"Sombra (%)",0,100,&Style::shade},{Offset,L"Distância (px)",0,16,&Style::distance},
    {Blur,L"Suavidade (px)",0,12,&Style::blur},{Radius,L"Cantos (px)",0,40,&Style::radius},
    {Gap,L"Espaço (px)",0,40,&Style::spacing}};
HWND panel, overlay;
HFONT font, titleFont;
HBRUSH background, controlBrush;
HANDLE job = nullptr, process = nullptr;
Style style;
int peakLevel = 0;
ULONGLONG lastPeak = 0, lastSignal = 0;
const W noSignal = L"Sem sinal · confira o canal de áudio";
W gpuName;
W state = L"Pausado", lastText, hotWarning;
W listeningStatus = L"Ouvindo";
std::vector<Endpoint> devices;
std::atomic<bool> cancelScan = false;
std::future<std::vector<OutputSignal>> scan;
ComPtr<IAudioMeterInformation> idleMeter;
int idleRow = -1;
bool idlePlayback = false;
std::vector<Display> monitors;
COLORREF accent;
const COLORREF bg = RGB(13, 18, 29), surface = RGB(31, 42, 60), fg = RGB(231, 242, 242), muted = RGB(171, 190, 211);
HWND item(int id)
{
    return GetDlgItem(panel, id);
}
void update()
{
    InvalidateRect(panel, nullptr, FALSE);
}
void showPanel()
{
    ShowWindow(panel, SW_RESTORE);
    SetForegroundWindow(panel);
}
extern CaptionFlow flow;
void unlock(bool);
bool listening=false;
ULONG_PTR requestId=0;
void sendMode(EngineMode mode)
{
    requestId=(requestId & ~ULONG_PTR(3))+4+mode;
    if(!SetPropW(panel,engineProperty,(HANDLE)requestId))
        throw std::runtime_error("Falha ao configurar o motor");
    listening=mode==Listening;
}
void shutdownEngine()
{
    if (job)
    {
        CloseHandle(job);
        job = nullptr;
    }
    if (process)
    {
        WaitForSingleObject(process, 3000);
        CloseHandle(process);
        process = nullptr;
    }
}
void stop(bool normal = true)
{
    if(process)
    {
        try { sendMode(Paused); }
        catch(...) { shutdownEngine(); }
    }
    listening=false;
    ShowWindow(overlay, SW_HIDE);
    KillTimer(panel, 2);
    lastText.clear();
    flow.reset();
    unlock(false);
    lastSignal = 0;
    if (normal)
    {
        state = L"Pausado";
        SetWindowTextW(panel, L"WinterTranslate");
    }
    SetWindowTextW(item(Toggle), L"Iniciar legendas");
    update();
}
void preview(const W &msg);
void animate();
void start(bool preload=false)
{
    try
    {
        if(process && WaitForSingleObject(process,0)!=WAIT_TIMEOUT) shutdownEngine();
        if(!process)
        {
            W args=L"--worker "+std::to_wstring((uintptr_t)panel);
            Hardware hw;
            if(!hw.gpu && preload) return;
#ifdef WT_PUBLIC
            if(!hw.gpu)
            {
                if(!confirmSlowMode(panel)) {state=L"Pausado";update();return;}
                args+=L" --cpu-confirmed";
            }
#endif
            sendMode(preload ? Preload : Listening);
            job=makeJob();
            process=launch(base()/L"WinterTranslate.exe",args,job);
        }
        else sendMode(preload ? Preload : Listening);
        state=preload ? L"Preparando modelos…" : L"Iniciando captura…";
        if(!preload)
        {
            flow.reset();
            animate();
            SetWindowTextW(item(Toggle), L"Pausar legendas");
        }
        update();
    }
    catch (const winrt::hresult_error &e)
    {
        state=L"Falha ao consultar o hardware.";
        MessageBoxW(panel,e.message().c_str(),L"WinterTranslate",MB_ICONERROR);
        shutdownEngine();
        stop(false);
    }
    catch (const std::exception &e)
    {
        state = utf(e.what());
        shutdownEngine();
        stop(false);
        showPanel();
    }
}
HWND add(int id, const wchar_t *cls, const wchar_t *label, DWORD flags)
{
    auto c = CreateWindowExW(0, cls, label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | flags, 0, 0, 10, 10, panel,
                             (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    SendMessage(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}
void append(int id, const W &s)
{
    SendMessageW(item(id), CB_ADDSTRING, 0, (LPARAM)s.c_str());
}
int index(int id)
{
    return (int)SendMessage(item(id), CB_GETCURSEL, 0, 0);
}
void selectIndex(int id, int i)
{
    SendMessage(item(id), CB_SETCURSEL, i, 0);
}
W label(int id)
{
    int n = GetWindowTextLength(item(id));
    W s(n + 1, 0);
    GetWindowText(item(id), s.data(), n + 1);
    s.resize(n);
    return s;
}
struct TimingField { int id; const wchar_t *key, *name; int def, low, high; };
TimingField timing[] = {
    {Lines,L"StackLines",L"Linhas simultâneas",5,1,10},
    {Hold,L"DisplayMs",L"Leitura mínima (s)",4000,500,30000},
    {MinAudio,L"MinAudioMs",L"Áudio mínimo (s)",400,100,8000},
    {MaxAudio,L"MaxAudioMs",L"Áudio máximo (s)",2000,400,8000},
    {Silence,L"SilenceMs",L"Pausa na fala (s)",300,60,3000}
};
const wchar_t *spokenNames[] = {L"Automático",L"English",L"中文",L"Deutsch",L"Español",L"Русский",L"한국어",L"Français",L"日本語",L"Português",L"Türkçe",L"Polski",L"Català",L"Nederlands",L"العربية",L"Svenska",L"Italiano"};
int page=0;
bool dragging=false, formReady=false;
CaptionFlow flow;
W showValue(int id, int value)
{
    if (id==Lines) return std::to_wstring(value);
    W s=std::to_wstring(1000+value%1000).substr(1);
    while (s.size()>1 && s.back()==L'0') s.pop_back();
    return std::to_wstring(value/1000)+L","+s;
}
bool readTiming()
{
    int values[5]{};
    int i=0;
    for (auto &f: timing)
    {
        W input=label(f.id);
        std::replace(input.begin(),input.end(),L',',L'.');
        wchar_t *end=nullptr;
        double v=wcstod(input.c_str(),&end)*(f.id==Lines ? 1 : 1000);
        if (end==input.c_str() || *end || !std::isfinite(v) || v<f.low || v>f.high || (f.id==Lines && v!=floor(v)))
        {
            state=W(f.name)+L" entre "+showValue(f.id,f.low)+L" e "+showValue(f.id,f.high);
            update();
            return false;
        }
        values[i++]=(int)std::lround(v);
    }
    if (values[2]>values[3]) {state=L"Áudio mínimo maior que o máximo."; update(); return false;}
    flow.limit=values[0];
    flow.hold=values[1];
    flow.down=IsDlgButtonChecked(panel,Down)==BST_CHECKED;
    flow.screen=screenBounds(style);
    return true;
}
void saveTiming()
{
    for (auto &f:timing)
    {
        W input=label(f.id);
        std::replace(input.begin(),input.end(),L',',L'.');
        save(f.key,(int)std::lround(wcstod(input.c_str(),nullptr)*(f.id==Lines ? 1 : 1000)));
    }
    save(L"Down",int(flow.down));
    save(L"Spoken",index(Spoken));
    save(L"VoiceFilter",index(Filter));
}
void animate()
{
    std::vector<VisibleRow> rows;
    if (flow.tick(GetTickCount64(),style,rows))
    {
        if (rows.empty())
        {
            ShowWindow(overlay,SW_HIDE);
            SetWindowTextW(overlay,L"");
        }
        else
        {
            W text;
            if (!flow.down) std::reverse(rows.begin(),rows.end());
            for (auto &row:rows) { if (!text.empty()) text+=L"\n"; text+=row.text; }
            if (text!=lastText) { SetWindowTextW(overlay,text.c_str()); lastText=text; }
            if (!drawRows(overlay,rows,style,flow.down,flow.screen))
            {
                state=L"Falha ao desenhar legenda.";
                update();
                flow.reset();
                ShowWindow(overlay,SW_HIDE);
            }
        }
    }
    if (flow.rows.empty() && flow.pending.empty()) { KillTimer(panel,2); lastText.clear(); }
}
void queueCaption(const W &s,bool end)
{
    flow.enqueue(s,end);
    if (!flow.pending.empty())
    {
        SetTimer(panel,2,20,nullptr);
        animate();
    }
}
void unlock(bool enabled)
{
    dragging=enabled;
    LONG_PTR flags=GetWindowLongPtrW(overlay,GWL_EXSTYLE);
    SetWindowLongPtrW(overlay,GWL_EXSTYLE,enabled ? flags & ~WS_EX_TRANSPARENT : flags | WS_EX_TRANSPARENT);
    SetWindowTextW(item(Drag),enabled ? L"Fixar posição" : L"Destravar e arrastar");
}
LRESULT CALLBACK overlayProc(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
    if (msg==WM_LBUTTONDOWN && dragging)
    {
        ReleaseCapture();
        SendMessageW(h,WM_NCLBUTTONDOWN,HTCAPTION,GetMessagePos());
        RECT r;
        GetWindowRect(h,&r);
        RECT d=flow.screen;
        int offset=lineHeight(style)/2+4;
        int y=flow.down ? r.top+offset : r.bottom-offset;
        style.x=std::clamp(MulDiv((r.left+r.right)/2-d.left,100,d.right-d.left),0,100);
        style.y=std::clamp(MulDiv(y-d.top,100,d.bottom-d.top),0,100);
        SetDlgItemInt(panel,Xpos,style.x,FALSE);
        SetDlgItemInt(panel,Ypos,style.y,FALSE);
        unlock(false);
        flow.dirty=true;
        SetTimer(panel,2,20,nullptr);
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}

void sources()
{
    try
    {
        idleRow = -1;
        devices = endpoints();
        monitors = displays();
        for (int id : {Device, InputDevice})
        {
            bool output = id == Device;
            W saved = setting(output ? L"OutputId" : L"InputId");
            if (saved.empty() && (number(L"Playback", 1) != 0) == output)
                saved = setting(L"Device");
            auto combo = item(id);
            SendMessage(combo, CB_RESETCONTENT, 0, 0);
            W defaultName = L"Padrão do Windows";
            ComPtr<IMMDevice> endpoint;
            LPWSTR endpointId = nullptr;
            if (SUCCEEDED(enumerator()->GetDefaultAudioEndpoint(output ? eRender : eCapture, eMultimedia, &endpoint))
                && SUCCEEDED(endpoint->GetId(&endpointId)))
            {
                for (const auto &dev : devices)
                    if (dev.id == endpointId) defaultName += L" · " + dev.label;
                CoTaskMemFree(endpointId);
            }
            append(id, defaultName);
            int selected = 0;
            for (int i = 1; i < (int)devices.size(); i++)
            {
                if (devices[i].playback != output)
                    continue;
                int row = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)devices[i].label.c_str());
                SendMessage(combo, CB_SETITEMDATA, row, i);
                if (devices[i].id == saved)
                    selected = row;
            }
            selectIndex(id, selected);
        }
        SendMessage(item(Monitor), CB_RESETCONTENT, 0, 0);
        int m = 0;
        for (int i = 0; i < (int)monitors.size(); i++)
        {
            auto &r = monitors[i].bounds;
            append(Monitor, monitors[i].name + L"   ·   " + std::to_wstring(r.right - r.left) + L" × " +
                                std::to_wstring(r.bottom - r.top));
            if (monitors[i].name == style.monitor)
                m = i;
        }
        selectIndex(Monitor, m);
    }
    catch (const std::exception &e)
    {
        state = utf(e.what());
        update();
    }
}
W gpuInfo()
{
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
        return L"GPU indisponível";
    for (UINT i = 0;; ++i)
    {
        ComPtr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(i, &adapter))) break;
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && desc.VendorId == 0x10de && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
            return W(desc.Description) + L"   ·   " + std::to_wstring((int)std::lround(desc.DedicatedVideoMemory / 1073741824.0)) + L" GB";
    }
    return L"GPU NVIDIA indisponível";
}
bool bindHot(WORD key)
{
    BYTE flags = HIBYTE(key);
    UINT mods = MOD_NOREPEAT;
    if (flags & HOTKEYF_CONTROL)
        mods |= MOD_CONTROL;
    if (flags & HOTKEYF_ALT)
        mods |= MOD_ALT;
    if (flags & HOTKEYF_SHIFT)
        mods |= MOD_SHIFT;
    return LOBYTE(key) && RegisterHotKey(panel, 1, mods, LOBYTE(key));
}
LRESULT CALLBACK darkField(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR)
{
    if(msg==WM_NCDESTROY) RemoveWindowSubclass(h,darkField,id);
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_PAINT || msg==WM_PRINTCLIENT || msg==WM_PRINT)
    {
        PAINTSTRUCT ps{};
        auto dc=msg==WM_PAINT?BeginPaint(h,&ps):(HDC)wp;
        RECT r; GetClientRect(h,&r);
        FillRect(dc,&r,controlBrush);
        bool active=GetFocus()==h;
        HBRUSH outline=CreateSolidBrush(active?accent:RGB(58,74,96));
        FrameRect(dc,&r,outline);
        DeleteObject(outline);
        HGDIOBJ old=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,fg);
        W s;
        if(id==Hot)
        {
            WORD k=(WORD)SendMessage(h,HKM_GETHOTKEY,0,0);
            if(HIBYTE(k)&HOTKEYF_CONTROL) s+=L"Ctrl + ";
            if(HIBYTE(k)&HOTKEYF_SHIFT) s+=L"Shift + ";
            if(HIBYTE(k)&HOTKEYF_ALT) s+=L"Alt + ";
            wchar_t text[100]{};
            GetKeyNameTextW((MapVirtualKeyW(LOBYTE(k),MAPVK_VK_TO_VSC)<<16)|((HIBYTE(k)&HOTKEYF_EXT)?1<<24:0),text,100);
            s+=text;
            if(s.empty()) s=L"Pressione as teclas";
        }
        else
        {
            int n=(int)SendMessage(h,CB_GETCURSEL,0,0);
            if(n>=0)
            {
                int size=(int)SendMessage(h,CB_GETLBTEXTLEN,n,0);
                s.resize(size+1);
                SendMessage(h,CB_GETLBTEXT,n,(LPARAM)s.data());
                s.resize(size);
            }
            auto pen=CreatePen(PS_SOLID,2,active?accent:muted);
            auto p=SelectObject(dc,pen);
            int y=r.bottom/2;
            MoveToEx(dc,r.right-22,y-2,nullptr);LineTo(dc,r.right-17,y+3);LineTo(dc,r.right-12,y-2);
            SelectObject(dc,p);DeleteObject(pen);
        }
        r.left+=10;r.right-=31;
        DrawTextW(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        SelectObject(dc,old);
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    auto value=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_KEYUP||msg==WM_KEYDOWN||msg==CB_SETCURSEL||msg==WM_LBUTTONUP)
        InvalidateRect(h,nullptr,FALSE);
    return value;
}

void form()
{
    style.read();
    accent = number(L"Accent", RGB(80, 209, 185));
#ifdef WT_PUBLIC
    try { Hardware hw;gpuName=hw.gpu ? L"DirectML  /  "+hw.name : L"CPU  /  Sem GPU dedicada"; }
    catch (...) {gpuName=L"Dispositivo indisponível";}
#else
    gpuName=gpuInfo();
#endif
    for (int id : {Device, InputDevice, ListenMode, Model, Monitor})
        add(id, WC_COMBOBOX, L"", CBS_DROPDOWNLIST | WS_VSCROLL);
    add(Spoken, WC_COMBOBOX, L"", CBS_DROPDOWNLIST | WS_VSCROLL);
    for (auto name:spokenNames) append(Spoken,name);
    selectIndex(Spoken,std::clamp(number(L"Spoken",0),0,16));
    for (auto &f:timing)
    {
        auto edit=add(f.id,L"EDIT",showValue(f.id,std::clamp(number(f.key,f.def),f.low,f.high)).c_str(),ES_CENTER|WS_BORDER);
        SendMessage(edit,EM_SETLIMITTEXT,6,0);
    }
    add(Filter,WC_COMBOBOX,L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto label:{L"Desligado",L"Leve",L"Equilibrado",L"Forte · música e ruído"})append(Filter,label);
    selectIndex(Filter,std::clamp(number(L"VoiceFilter",2),0,3));
    add(Down,L"BUTTON",L"",BS_AUTOCHECKBOX);
    CheckDlgButton(panel,Down,number(L"Down",0) ? BST_CHECKED : BST_UNCHECKED);
    int tab=Page;
    for(auto title:{L"Áudio",L"Ritmo",L"Fonte",L"Efeitos",L"Tela"})
        add(tab++,L"BUTTON",title,BS_OWNERDRAW);
    add(ShadowColor,L"BUTTON",L"Sombra",BS_OWNERDRAW);
    add(Face,WC_COMBOBOX,L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    LOGFONTW query{};query.lfCharSet=DEFAULT_CHARSET;
    std::set<W> names;
    auto dc=GetDC(panel);
    EnumFontFamiliesExW(dc,&query,collectTypeface,(LPARAM)&names,0);
    ReleaseDC(panel,dc);
    for(auto &name:names) if(FontFamily(name.c_str()).IsAvailable()) append(Face,name);
    auto faceIndex=SendMessageW(item(Face),CB_FINDSTRINGEXACT,-1,(LPARAM)style.face.c_str());
    if(faceIndex<0) faceIndex=SendMessageW(item(Face),CB_FINDSTRINGEXACT,-1,(LPARAM)L"Segoe UI");
    selectIndex(Face,(int)faceIndex);
    style.face=label(Face);
    add(Align,WC_COMBOBOX,L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto a:{L"Esquerda",L"Centro",L"Direita"}) append(Align,a);
    selectIndex(Align,style.align);
    for(int id:{Bold,Italic}){
        add(id,L"BUTTON",L"",BS_AUTOCHECKBOX);
        CheckDlgButton(panel,id,(id==Bold?style.weight:style.italic)?BST_CHECKED:BST_UNCHECKED);
    }
    add(Drag,L"BUTTON",L"Destravar e arrastar",BS_OWNERDRAW);
    append(ListenMode, L"Som do computador");
    append(ListenMode, L"Microfone ou cabo");
    selectIndex(ListenMode, number(L"Playback", 1) ? 0 : 1);
#ifdef WT_PUBLIC
    add(Target,WC_COMBOBOX,L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    append(Target,L"English");append(Target,L"Original");
    selectIndex(Target,setting(L"Target")==L"Original");
    int chosen=0;
    int i=0;
    for(const auto &v:variants)
    {
        auto dir=base()/L"models"/v.key;
        if(!fs::exists(dir/L"vocab.bin") || !fs::exists(dir/L"audio0.onnx"))continue;
        int row=(int)SendMessageW(item(Model),CB_ADDSTRING,0,(LPARAM)(W(L"Whisper ")+v.name).c_str());
        SendMessage(item(Model),CB_SETITEMDATA,row,&v-variants);
        if(setting(L"Whisper",L"small")==v.key)chosen=row;
        ++i;
    }
    selectIndex(Model,chosen);
    if(i==0) state=L"Instale um modelo pelo instalador.";
    else if(SendMessage(item(Model),CB_GETITEMDATA,chosen,0)==4)selectIndex(Target,1);
#else
    add(Target, WC_COMBOBOX, L"", CBS_DROPDOWN | WS_VSCROLL | CBS_AUTOHSCROLL);
    for (auto lang : {L"English", gemmaEnglish, L"Português (Brasil)", L"Español", L"Français", L"Deutsch", L"Italiano", L"Türkçe",
                      L"日本語", L"中文", L"Русский", L"한국어", L"العربية"})
        append(Target, lang);
    append(Target,L"Original");
    SetWindowText(item(Target), setting(L"Target", L"English").c_str());
    append(Model, L"Whisper Small   ·   rápido");
    append(Model, L"Whisper Large v3   ·   precisão");
    selectIndex(Model, setting(L"Whisper", L"small") == L"large-v3");
#endif
    add(Hot, HOTKEY_CLASS, L"", WS_BORDER);
    WORD hk = (WORD)number(L"Hotkey", MAKEWORD('N', HOTKEYF_ALT));
    SendMessage(item(Hot), HKM_SETHOTKEY, hk, 0);
    if (!bindHot(hk))
        hotWarning = L"Atalho ocupado. Escolha outro.";
    for (auto &f : fields)
    {
        auto edit = add(f.id, L"EDIT", std::to_wstring(style.*(f.member)).c_str(), ES_NUMBER | ES_CENTER | WS_BORDER);
        SendMessage(edit, EM_SETLIMITTEXT, 3, 0);
    }
    for (auto [id, s] : std::initializer_list<std::pair<int, const wchar_t *>>{{TextColor, L"Texto"},
                                                                               {EdgeColor, L"Contorno"},
                                                                               {BackColor, L"Fundo"},
                                                                               {Accent, L"Tema"},
                                                                               {Preview, L"Prévia"},
                                                                               {Apply, L"Salvar"},
                                                                               {Toggle, L"Iniciar legendas"},
                                                                               {DetectOutput, L"Detectar som do PC"},
                                                                               {Refresh, L"Atualizar canais"}})
        add(id, L"BUTTON", s, BS_OWNERDRAW);
    sources();
    for(int id:{Device,InputDevice,ListenMode,Model,Monitor,Spoken,Face,Align,Hot,Filter})
        SetWindowSubclass(item(id),darkField,id,0);
#ifdef WT_PUBLIC
    SetWindowSubclass(item(Target),darkField,Target,0);
#endif
    formReady=true;
}
struct Caption
{
    W text;
    int x, y;
};
std::vector<Caption> captions;
void layout()
{
    if (!formReady || !item(Device))
        return;
    RECT r;
    GetClientRect(panel, &r);
    int w = r.right, m = 26, gap = 24, col = (w - 2 * m - gap) / 2, right = m + col + gap;
    captions.clear();
    auto place = [&](int id, int x, int y, int width, int h = 30) { MoveWindow(item(id), x, y, width, h, TRUE); };
    std::vector<int> visible;
    auto show=[&](int id,int x,int y,int width,int height=34){
        visible.push_back(id);
        place(id,x,y,width,height);
    };
    auto input=[&](int id,const wchar_t *name,int x,int y,int width,int height=30) {
        captions.push_back({name,x,y});
        show(id,x,y+23,width,height);
    };
    int avail=w-2*m,cw=(avail-3*16)/4;
    for(int i=0;i<5;++i) show(Page+i,m+i*(avail+6)/5,79,(avail+6)/5-6,35);
    int y=264;
    auto half=[&](int id,const wchar_t *name,int side,int row,int height=30){
        input(id,name,side?right:m,y+row*68,col,height);
    };
    auto quarter=[&](int id,const wchar_t *name,int side,int row){
        input(id,name,m+side*(cw+16),y+row*68,cw);
    };
    auto checkBox=[&](int id,const wchar_t *text,int x,int row){
        show(id,x,y+row*68+23,18,26);
        captions.push_back({text,x+25,y+row*68+26});
    };
    if (page==0)
    {
        half(ListenMode,L"Capturar",0,0,145);
        half(index(ListenMode)==0 ? Device : InputDevice,L"Dispositivo",1,0,340);
        half(Spoken,L"Idioma falado",0,1,310);
        half(Target,L"Legendas",1,1,300);
        half(Model,L"Reconhecimento",0,2,160);
        half(Hot,L"Atalho global",1,2,30);
        show(DetectOutput,m,y+210,col);
        show(Refresh,right,y+210,col);
    }
    else if(page==1)
    {
        half(Lines,L"Máximo de linhas",0,0);
        half(Hold,L"Leitura por linha (s)",1,0);
        half(MinAudio,L"Áudio mínimo (s)",0,1);
        half(MaxAudio,L"Áudio máximo (s)",1,1);
        half(Silence,L"Pausa na fala (s)",0,2);
        half(Gap,L"Espaço entre linhas (px)",1,2);
        checkBox(Down,L"Rolar para baixo",m,3);
        half(Filter,L"Filtro de voz",1,3,200);
    }
    else if(page==2)
    {
        half(Face,L"Fonte",0,0,280);
        quarter(FontPixels,L"Tamanho (px)",2,0);
        quarter(Ink,L"Opacidade (%)",3,0);
        half(Align,L"Alinhamento",0,1,160);
        checkBox(Bold,L"Negrito",m+2*(cw+16),1);
        checkBox(Italic,L"Itálico",m+3*(cw+16),1);
        show(TextColor,m,y+149,col,39);
        show(BackColor,right,y+149,col,39);
        half(Back,L"Opacidade do fundo (%)",0,3);
        half(Radius,L"Cantos do fundo (px)",1,3);
    }
    else if(page==3)
    {
        show(EdgeColor,m,y+4,col,40);
        show(ShadowColor,right,y+4,col,40);
        half(Stroke,L"Espessura (px)",0,1);
        half(Offset,L"Distância (px)",1,1);
        half(Edge,L"Opacidade do contorno (%)",0,2);
        half(Shade,L"Opacidade da sombra (%)",1,2);
        half(Blur,L"Suavidade da sombra (px)",1,3);
    }
    else
    {
        input(Monitor,L"Monitor",m,y,avail,205);
        half(Xpos,L"Horizontal (%)",0,1);
        half(Ypos,L"Vertical (%)",1,1);
        half(Width,L"Largura máxima (%)",0,2);
        show(Drag,right,y+158,col);
        show(Accent,m,y+213,col);
    }
    int bottom=r.bottom-50;
    show(Preview,m,bottom,122,35);
    show(Apply,m+135,bottom,122,35);
    show(Toggle,w-m-185,bottom,185,35);
    for(int id=Device; id<LastControl; ++id)
        if(item(id)) ShowWindow(item(id),std::find(visible.begin(),visible.end(),id)==visible.end()?SW_HIDE:SW_SHOWNA);
    update();
}


void paint()
{
    PAINTSTRUCT ps;
    HDC output = BeginPaint(panel, &ps);
    int width = ps.rcPaint.right - ps.rcPaint.left;
    int height = ps.rcPaint.bottom - ps.rcPaint.top;
    HDC buffer = CreateCompatibleDC(output);
    HBITMAP bitmap = buffer ? CreateCompatibleBitmap(output, width, height) : nullptr;
    HGDIOBJ old = bitmap ? SelectObject(buffer, bitmap) : nullptr;
    HDC dc = old ? buffer : output;
    if (old) SetViewportOrgEx(buffer, -ps.rcPaint.left, -ps.rcPaint.top, nullptr);
    RECT r;
    GetClientRect(panel, &r);
    FillRect(dc, &r, background);
    SetBkMode(dc, TRANSPARENT);
    auto draw = [&](int x, int y, const W &t, COLORREF c, HFONT f) {
        SelectObject(dc, f);
        SetTextColor(dc, c);
        TextOutW(dc, x, y, t.c_str(), (int)t.size());
    };
    for(int i=0;i<7;++i)
    {
        int height=std::array<int,7>{7,15,25,12,30,18,8}[i];
        RECT bar{26+i*5,30-height/2,29+i*5,30+(height+1)/2};
        auto brush=CreateSolidBrush(accent);FillRect(dc,&bar,brush);DeleteObject(brush);
    }
    draw(72, 13, L"WinterTranslate", fg, titleFont);
    RECT deviceRect{330,19,r.right-26,44};
    SelectObject(dc,font);SetTextColor(dc,muted);
    DrawTextW(dc,gpuName.c_str(),-1,&deviceRect,DT_RIGHT|DT_SINGLELINE|DT_END_ELLIPSIS);
    draw(26, 50, (listening || scan.valid() || hotWarning.empty()) ? state.substr(0, 51) : hotWarning, accent, font);
    const int start = r.right / 2 + 10, end = r.right - 26;
    draw(start, 50, L"Volume", muted, font);
    RECT rail{start + 78, 56, end, 63};
    FillRect(dc, &rail, controlBrush);
    if (peakLevel > 0 && GetTickCount64() - lastPeak < 500)
    {
        rail.right = rail.left + (rail.right - rail.left) * peakLevel / 100;
        auto meter = CreateSolidBrush(peakLevel > 96 ? RGB(255, 181, 93) : accent);
        FillRect(dc, &rail, meter);
        DeleteObject(meter);
    }
    if(ps.rcPaint.bottom>127 && ps.rcPaint.top<244) drawScene(dc,r.right,style);
    for (auto &c : captions)
        draw(c.x, c.y, c.text, muted, font);
    if (old)
    {
        SetViewportOrgEx(buffer, 0, 0, nullptr);
        BitBlt(output, ps.rcPaint.left, ps.rcPaint.top, width, height, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (buffer) DeleteDC(buffer);
    EndPaint(panel, &ps);
}
void button(DRAWITEMSTRUCT *b)
{
    int id = b->CtlID;
    RECT r = b->rcItem;
    bool tab=id>=Page && id<=ScreenTab;
    bool primary=id==Toggle || (tab && id==Page+page);
    HBRUSH brush = CreateSolidBrush(primary ? accent : surface);
    FillRect(b->hDC, &r, brush);
    DeleteObject(brush);
    if ((id >= TextColor && id <= Accent) || id==ShadowColor)
    {
        COLORREF sw[] = {style.fg, style.outline, style.bg, accent};
        RECT chip{14, (r.bottom-18)/2, 32, (r.bottom+18)/2};
        auto c = CreateSolidBrush(id==ShadowColor ? style.shadow : sw[id - TextColor]);
        FillRect(b->hDC, &chip, c);
        DeleteObject(c);
        FrameRect(b->hDC, &chip, (HBRUSH)GetStockObject(GRAY_BRUSH));
    }
    SetBkMode(b->hDC, TRANSPARENT);
    SetTextColor(b->hDC, primary ? bg : fg);
    SelectObject(b->hDC, font);
    auto s = label(id);
    DrawText(b->hDC, s.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if ((b->itemState & ODS_FOCUS) && !(SendMessageW(panel,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))
        DrawFocusRect(b->hDC, &r);
}
bool gather()
{
    for (auto &f : fields)
    {
        BOOL valid;
        int v = GetDlgItemInt(panel, f.id, &valid, FALSE);
        if (!valid || v < f.low || v > f.high)
        {
            page=(f.id==Gap?1:f.id==Stroke||f.id==Edge||f.id==Blur||f.id==Offset||f.id==Shade?3:
                 f.id==Width||f.id==Xpos||f.id==Ypos?4:2);
            layout();
            state = W(f.name) + L" deve estar entre " + std::to_wstring(f.low) + L" e " + std::to_wstring(f.high);
            update();
            SetFocus(item(f.id));
            return false;
        }
        style.*(f.member) = v;
    }
    style.face=label(Face);style.align=index(Align);
    style.weight=IsDlgButtonChecked(panel,Bold)==BST_CHECKED;
    style.italic=IsDlgButtonChecked(panel,Italic)==BST_CHECKED;
    int m = index(Monitor);
    if (m >= 0 && m < (int)monitors.size())
        style.monitor = monitors[m].name;
    return readTiming();
}
bool apply(bool restart)
{
    if (!gather())
        return false;
    auto engineSettings = [] {
        std::vector<W> values;
        for (auto key : {L"Playback",L"Device",L"Whisper",L"Target",L"Spoken",L"MinAudioMs",L"MaxAudioMs",L"SilenceMs",L"VoiceFilter"})
            values.push_back(setting(key));
        return values;
    };
    auto before = engineSettings();
    W target = label(Target);
#ifdef WT_PUBLIC
    auto mi=SendMessage(item(Model),CB_GETITEMDATA,index(Model),0);
    if(mi<0 || mi>=std::size(variants)){state=L"Execute o instalador para adicionar um modelo.";update();return false;}
    if(mi==4 && target!=L"Original")
    {
        MessageBoxW(panel,L"Turbo transcreve no idioma falado. Para traduzir, escolha outro modelo.",L"Whisper Turbo",MB_ICONINFORMATION);
        return false;
    }
#endif
    if (target.empty() || target.size() > 60)
    {
        state = L"Informe um idioma de saída.";
        update();
        return false;
    }
    WORD key = (WORD)SendMessage(item(Hot), HKM_GETHOTKEY, 0, 0),
         old = (WORD)number(L"Hotkey", MAKEWORD('N', HOTKEYF_ALT));
    if (key != old)
    {
        UnregisterHotKey(panel, 1);
        if (bindHot(key))
        {
            hotWarning.clear();
            save(L"Hotkey", key);
        }
        else
        {
            bindHot(old);
            SendMessage(item(Hot), HKM_SETHOTKEY, old, 0);
            hotWarning = L"Atalho ocupado. Use o botão Iniciar.";
        }
    }
    bool playback = index(ListenMode) == 0;
    for (int id : {Device, InputDevice})
    {
        int row = index(id);
        int d = row > 0 ? (int)SendMessage(item(id), CB_GETITEMDATA, row, 0) : 0;
        W chosen = (d > 0 && d < (int)devices.size()) ? devices[d].id : L"";
        save(id == Device ? L"OutputId" : L"InputId", chosen);
        if ((id == Device) == playback)
            save(L"Device", chosen);
    }
    save(L"Playback", (int)playback);
    save(L"Target", target);
#ifdef WT_PUBLIC
    save(L"Whisper",W(variants[mi].key));
#else
    save(L"Whisper", W(index(Model) == 1 ? L"large-v3" : L"small"));
#endif
    saveTiming();
    unlock(false);
    style.write();
    save(L"Accent", (int)accent);
    flow.dirty=true;
    if (restart && process && before!=engineSettings())
        start(!listening);
    else if (!listening)
        state = L"Ajustes salvos";
    update();
    return true;
}
void refreshMeter()
{
    RECT r;
    GetClientRect(panel, &r);
    r.left = r.right / 2 + 88;
    r.right -= 26;
    r.top = 56;
    r.bottom = 63;
    InvalidateRect(panel, &r, FALSE);
}
void idleLevel()
{
    if (listening || !IsWindowVisible(panel) || IsIconic(panel))
    {
        idleMeter.Reset();
        idleRow = -1;
        return;
    }
    bool playback = index(ListenMode) == 0;
    int id = playback ? Device : InputDevice;
    int row = index(id);
    if (idleRow != row || idlePlayback != playback)
    {
        idleRow = row;
        idlePlayback = playback;
        Endpoint ep{L"", L"", playback};
        int i = row > 0 ? (int)SendMessage(item(id), CB_GETITEMDATA, row, 0) : 0;
        if (i > 0 && i < (int)devices.size()) ep = devices[i];
        try { idleMeter = deviceMeter(ep); }
        catch (const std::exception &) { idleMeter.Reset(); }
    }
    float peak = 0;
    if (idleMeter && FAILED(idleMeter->GetPeakValue(&peak))) { idleMeter.Reset(); idleRow = -1; }
    int level = std::clamp((int)std::lround((60 + 20 * std::log10(std::max(peak, 0.001f))) * 100 / 60), 0, 100);
    lastPeak = GetTickCount64();
    if (level != peakLevel) { peakLevel = level; refreshMeter(); }
}
void beginScan()
{
    if (scan.valid()) { cancelScan = true; return; }
    stop();
    cancelScan = false;
    state = L"Procurando som nas saídas do PC…";
    try
    {
        scan = std::async(std::launch::async, scanOutputs, devices, std::ref(cancelScan));
        SetWindowTextW(item(DetectOutput), L"Cancelar busca");
    }
    catch (const std::exception &e) { state = utf(e.what()); }
    update();
}
void completeScan()
{
    if (!scan.valid() || scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    SetWindowTextW(item(DetectOutput), L"Detectar som do PC");
    std::vector<OutputSignal> results;
    try { results = scan.get(); }
    catch (const std::exception &e) { state = utf(e.what()); update(); return; }
    if (cancelScan) { if (!listening) state = L"Busca cancelada"; update(); return; }
    bool opened = std::any_of(results.begin(), results.end(), [](auto &r){ return r.opened; });
    results.erase(std::remove_if(results.begin(), results.end(), [](auto &r){ return r.audible < 2; }),results.end());
    if (results.empty())
    {
        state = opened ? L"Sem som. Reproduza o vídeo e repita a busca." : L"Windows não permitiu ler as saídas de áudio.";
        update(); return;
    }
    size_t chosen = 0;
    if (results.size() > 1)
    {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"Escolha uma saída com sinal");
        for (size_t i=0; i<results.size(); ++i)
            AppendMenuW(menu, MF_STRING, i+1, results[i].endpoint.label.c_str());
        RECT r; GetWindowRect(item(DetectOutput), &r);
        int command = TrackPopupMenu(menu, TPM_RETURNCMD, r.left,r.bottom,0,panel,nullptr);
        DestroyMenu(menu);
        if (!command) { state=L"Seleção cancelada"; update(); return; }
        chosen = (size_t)command-1;
    }
    for (int row=1; row<SendMessage(item(Device),CB_GETCOUNT,0,0); ++row)
    {
        int i=(int)SendMessage(item(Device),CB_GETITEMDATA,row,0);
        if (i<=0 || i>=(int)devices.size() || devices[i].id!=results[chosen].endpoint.id) continue;
        selectIndex(Device,row);
        selectIndex(ListenMode,0);
        if (apply(false)) start();
        return;
    }
    state=L"Dispositivo desconectado. Atualize os canais."; update();
}
void preview(const W &msg)
{
    flow.reset();
    queueCaption(msg,true);
}
void colorPicker(int id)
{
    COLORREF *colors[] = {&style.fg, &style.outline, &style.bg, &accent};
    static COLORREF custom[16]{};
    CHOOSECOLOR cc{sizeof(cc)};
    cc.hwndOwner = panel;
    cc.lpCustColors = custom;
    auto selected=id==ShadowColor ? &style.shadow : colors[id-TextColor];
    cc.rgbResult=*selected;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColor(&cc))
    {
        *selected=cc.rgbResult;
        InvalidateRect(item(id), nullptr, TRUE);
        InvalidateRect(item(Toggle), nullptr, TRUE);
        update();
    }
}
void tray(DWORD action)
{
    NOTIFYICONDATA ni{sizeof(ni)};
    ni.hWnd = panel;
    ni.uID = 1;
    ni.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    ni.uCallbackMessage = WM_APP + 1;
    ni.hIcon = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(1));
    wcscpy_s(ni.szTip, L"WinterTranslate");
    Shell_NotifyIcon(action, &ni);
}
void position()
{
    if (IsIconic(panel) || IsZoomed(panel))
        return;
    RECT r;
    GetWindowRect(panel, &r);
    save(L"PanelX", r.left);
    save(L"PanelY", r.top);
    save(L"PanelW", r.right - r.left);
    save(L"PanelH", r.bottom - r.top);
}
LRESULT CALLBACK wnd(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        panel = h;
        form();
        tray(NIM_ADD);
        SetTimer(h, 1, 500, nullptr);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize = {800, 620};
        return 0;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED)
            ShowWindow(h, SW_HIDE);
        else
            layout();
        return 0;
    case WM_EXITSIZEMOVE:
        position();
        return 0;
    case WM_PAINT:
        paint();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON)
        {
            button((DRAWITEMSTRUCT *)lp);
            return TRUE;
        }
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC: {
        auto dc = (HDC)wp;
        SetTextColor(dc, fg);
        SetBkColor(dc, surface);
        return (LRESULT)controlBrush;
    }
    case WM_COMMAND:
        if(formReady && (HIWORD(wp)==EN_CHANGE || HIWORD(wp)==CBN_SELCHANGE ||
           (HIWORD(wp)==BN_CLICKED && (LOWORD(wp)==Bold || LOWORD(wp)==Italic))))
        {
            for(auto &f:fields) if(f.id==LOWORD(wp)){
                BOOL valid;int v=GetDlgItemInt(panel,f.id,&valid,FALSE);
                if(valid && v>=f.low && v<=f.high) style.*f.member=v;
            }
            if(LOWORD(wp)==Face) style.face=label(Face);
            style.align=index(Align);
            style.weight=IsDlgButtonChecked(panel,Bold)==BST_CHECKED;
            style.italic=IsDlgButtonChecked(panel,Italic)==BST_CHECKED;
            RECT rr;GetClientRect(panel,&rr);rr.top=127;rr.bottom=244;
            InvalidateRect(panel,&rr,FALSE);
#ifdef WT_PUBLIC
            if(LOWORD(wp)==Model && SendMessage(item(Model),CB_GETITEMDATA,index(Model),0)==4)
                selectIndex(Target,1);
#endif
            if(LOWORD(wp)==ListenMode) layout();
        }
        if (HIWORD(wp) == CBN_SELCHANGE && (LOWORD(wp) == Device || LOWORD(wp) == InputDevice))
        {
            if (scan.valid()) cancelScan = true;
            selectIndex(ListenMode, LOWORD(wp) == Device ? 0 : 1);
            if (listening) apply(true);
            return 0;
        }
        if (HIWORD(wp) == CBN_SELCHANGE && LOWORD(wp) == ListenMode && scan.valid()) cancelScan = true;
        if (HIWORD(wp) == CBN_SELCHANGE && LOWORD(wp) == ListenMode && listening)
        {
            apply(true);
            return 0;
        }
        if (HIWORD(wp) == BN_CLICKED)
        {
            int id = LOWORD(wp);
            if(id>=Page && id<=ScreenTab)
            {
                page=id-Page;
                for(int t=Page;t<=ScreenTab;++t) InvalidateRect(item(t),nullptr,FALSE);
                layout();return 0;
            }
            if (id==Drag && gather())
            {
                unlock(!dragging);
                if (dragging)
                {
                    flow.reset();
                    auto now=GetTickCount64();
                    flow.rows.push_back({L"Arraste esta legenda e salve os ajustes",now-300,now});
                    animate();
                }
                else { flow.reset(); animate(); }
                return 0;
            }
            if (id == DetectOutput) { beginScan(); return 0; }
            if (scan.valid()) cancelScan = true;
            if (id == Toggle)
            {
                if (listening)
                    stop();
                else if (apply(false))
                    start();
            }
            else if (id == Apply)
                apply(true);
            else if (id == Refresh)
                sources();
            else if (id == Preview && gather())
            {
                preview(L"WinterTranslate · A legenda aparece aqui.");
                queueCaption(L"As palavras entram aos poucos.",true);
                queueCaption(L"Cada linha tem seu tempo de leitura.",true);
            }
            else if ((id >= TextColor && id <= Accent)||id==ShadowColor)
                colorPicker(id);
        }
        return 0;
    case WM_APP + 2:
        if (listening && (ULONG_PTR)lp==requestId)
        {
            const int previousLevel = peakLevel;
            peakLevel = std::clamp((int)wp, 0, 100);
            lastPeak = GetTickCount64();
            if (lastSignal && peakLevel > 0)
            {
                lastSignal = lastPeak;
                if (state == noSignal)
                {
                    state = listeningStatus;
                    update();
                }
            }
            else if (lastSignal && lastPeak - lastSignal >= 5000 && state.find(L"Ouvindo") == 0)
            {
                state = noSignal;
                update();
            }
            if (previousLevel != peakLevel)
                refreshMeter();
        }
        return 0;
    case WM_COPYDATA: {
        auto p = (COPYDATASTRUCT *)lp;
        if (!process || wp!=requestId || !p || p->cbData < 2 || p->cbData > 65536 || p->cbData % 2)
            return FALSE;
        W s((wchar_t *)p->lpData, p->cbData / 2 - 1);
        if (p->dwData==2 || p->dwData==4 || p->dwData==5)
        {
            if (!dragging) queueCaption(s,p->dwData!=4);
        }
        else
        {
            state = s;
            SetWindowTextW(h, (L"WinterTranslate · " + state.substr(0, 120)).c_str());
            if (s.find(L"Ouvindo") == 0)
            {
                listeningStatus = state = s + L" · " + spokenNames[std::clamp(number(L"Spoken",0),0,16)];
                SetWindowTextW(h, (L"WinterTranslate · " + state).c_str());
                lastSignal = GetTickCount64();
                flow.reset();
                animate();
            }
            if (p->dwData == 3)
            {
                bool wasListening=listening;
                stop(false);
                if(!wasListening) { update(); return TRUE; }
                showPanel();
                MessageBoxW(panel,(s+L"\n\nConfira o modelo, o dispositivo e o driver. Clique em Iniciar para tentar novamente.").c_str(),L"WinterTranslate · Não foi possível continuar",MB_ICONERROR);
            }
            update();
        }
        return TRUE;
    }
    case WM_HOTKEY:
        if (scan.valid()) cancelScan = true;
        if (listening)
            stop();
        else if (apply(false))
            start();
        return 0;
    case WM_TIMER:
        if (wp == 3) { idleLevel(); return 0; }
        if (wp == 1) completeScan();
        if (wp == 1 && peakLevel && GetTickCount64() - lastPeak >= 500)
        {
            peakLevel = 0;
            refreshMeter();
        }
        if (wp == 2)
        {
            if (!dragging) animate();
        }
        else if (process && WaitForSingleObject(process, 0) == WAIT_OBJECT_0)
        {
            if (state.find(L"Ouvindo")==0 || state.find(L"Carregando") == 0)
                state = L"O motor encerrou. Confira o dispositivo.";
            shutdownEngine();
            stop(false);
            showPanel();
        }
        return 0;
    case WM_APP + 1:
        if (lp == WM_LBUTTONUP)
            showPanel();
        else if (lp == WM_RBUTTONUP)
        {
            HMENU menu = CreatePopupMenu();
            AppendMenu(menu, MF_STRING, 1, L"Abrir painel");
            AppendMenu(menu, MF_STRING, 2, listening ? L"Pausar" : L"Iniciar");
            AppendMenu(menu, MF_STRING, 3, L"Sair");
            POINT p;
            GetCursorPos(&p);
            SetForegroundWindow(h);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, p.x, p.y, 0, h, nullptr);
            DestroyMenu(menu);
            if (cmd == 1)
                showPanel();
            if (cmd == 2)
            {
                if (listening)
                    stop();
                else if (apply(false))
                    start();
            }
            if (cmd == 3)
                DestroyWindow(h);
        }
        return 0;
    case WM_SHOWWINDOW:
        if (wp) SetTimer(h, 3, 100, nullptr);
        else { KillTimer(h, 3); idleMeter.Reset(); idleRow = -1; }
        break;
    case WM_CLOSE:
        position();
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_DESTROY:
        cancelScan = true;
        shutdownEngine();
        RemovePropW(h,engineProperty);
        UnregisterHotKey(h, 1);
        tray(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    if (msg == RegisterWindowMessage(L"TaskbarCreated"))
        tray(NIM_ADD);
    return DefWindowProc(h, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    int argc;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 3 && W(argv[1]) == L"--worker")
        return worker((HWND)(uintptr_t)_wcstoui64(argv[2], nullptr, 10),argc==4 && W(argv[3])==L"--cpu-confirmed");
    if (argc >= 4 && W(argv[1]) == L"--test")
    {
        fs::create_directories(base()/L"build");
        std::ofstream log(base() / L"build" / L"test-result.txt");
        try
        {
            winrt::init_apartment();
            Speech speech;
            std::ifstream f(argv[2], std::ios::binary | std::ios::ate);
            auto n = (long long)f.tellg() / 4;
            if (n < 1 || n > 480000)
                throw std::runtime_error("Arquivo de teste inválido");
            std::vector<float> a(n);
            f.seekg(0);
            f.read((char *)a.data(), n * 4);
            bool en = W(argv[3]) == L"English";
            auto t = GetTickCount64();
            W text = speech.infer(a, en);
            log << bytes(text) << " (" << GetTickCount64() - t << " ms)\n" << std::flush;
            if (!en && W(argv[3])!=L"Original")
            {
                Gemma g;
                g.start();
                W translated = g.translate(text, W(argv[3])==gemmaEnglish ? W(L"English") : W(argv[3]), speech.spoken);
                if (translated.empty()) return 2;
                log << bytes(translated) << "\n";
            }
            return text.empty() ? 2 : 0;
        }
        catch (const winrt::hresult_error &e)
        {
            log<<bytes(e.message().c_str());
            return 1;
        }
        catch (const std::exception &e)
        {
            log << e.what();
            return 1;
        }
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE lock = CreateMutex(nullptr, FALSE, L"Local\\WinterTranslate.Panel");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        auto existing = FindWindow(L"WinterTranslatePanel", nullptr);
        if (existing)
        {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_WIN95_CLASSES | ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&cc);
    GdiplusStartupInput gi;
    ULONG_PTR token;
    GdiplusStartup(&token, &gi, nullptr);
    font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    titleFont =
        CreateFontW(-26, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    background = CreateSolidBrush(bg);
    controlBrush = CreateSolidBrush(surface);
    WNDCLASS wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = wnd;
    wc.hIcon = LoadIcon(instance, MAKEINTRESOURCE(1));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon=LoadIcon(instance,MAKEINTRESOURCE(1));
    wc.lpszClassName = L"WinterTranslatePanel";
    RegisterClass(&wc);
    WNDCLASS overlayClass{};
    overlayClass.lpfnWndProc = overlayProc;
    overlayClass.hInstance = instance;
    overlayClass.lpszClassName = L"WinterTranslateOverlay";
    RegisterClassW(&overlayClass);
    overlay = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                              overlayClass.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    int x = number(L"PanelX", 80), y = number(L"PanelY", 70), w = std::max(800, number(L"PanelW", 860)),
        h = std::max(620, number(L"PanelH", 640));
    POINT probe{x + 30, y + 15};
    if (!MonitorFromPoint(probe, MONITOR_DEFAULTTONULL))
    {
        x = 50;
        y = 40;
    }
    panel = CreateWindowW(wc.lpszClassName, L"WinterTranslate", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h, nullptr, nullptr,
                          instance, nullptr);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(panel, 20, &dark, sizeof(dark));
    showPanel();
    start(true);
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessage(panel, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    DestroyWindow(overlay);
    DeleteObject(font);
    DeleteObject(titleFont);
    DeleteObject(background);
    DeleteObject(controlBrush);
    GdiplusShutdown(token);
    CoUninitialize();
    CloseHandle(lock);
    return 0;
}
