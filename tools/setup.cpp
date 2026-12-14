#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <commctrl.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <array>
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"uuid.lib")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
namespace fs=std::filesystem;
using Microsoft::WRL::ComPtr;
struct Asset { const wchar_t *name; uint64_t size; unsigned char sha[32]; };
#include "payload.h"

void require(bool ok) { if(!ok) throw std::runtime_error("setup"); }
fs::path folder(REFKNOWNFOLDERID id)
{
    PWSTR p=nullptr;
    require(SUCCEEDED(SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&p)));
    fs::path result(p);
    CoTaskMemFree(p);
    return result;
}
void shortcut(const fs::path &target,const fs::path &link)
{
    ComPtr<IShellLinkW> s;
    require(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&s))));
    require(SUCCEEDED(s->SetPath(target.c_str())));
    require(SUCCEEDED(s->SetWorkingDirectory(target.parent_path().c_str())));
    ComPtr<IPersistFile> file;
    require(SUCCEEDED(s.As(&file)));
    require(SUCCEEDED(file->Save(link.c_str(),TRUE)));
}
struct Digest {
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    void begin(){
        require(!BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0));
        require(!BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0));
    }
    ~Digest(){ if(hash) BCryptDestroyHash(hash); if(algorithm) BCryptCloseAlgorithmProvider(algorithm,0); }
};
struct Progress {
    ComPtr<IProgressDialog> dialog;
    ~Progress(){ if(dialog) dialog->StopProgressDialog(); }
};
#include "model_install.hpp"
void unpack(const fs::path &self,const fs::path &dest,bool test,const Variant &v,const fs::path &source)
{
    uint64_t total=0,done=0;
    for(auto &a:assets) total+=a.size;
    require(fs::file_size(self)>total);
    fs::create_directories(dest);
    require(fs::space(dest).available>=total+uint64_t(v.installedMB)*1600000);
    std::vector<fs::path> install;
    for(auto &a:assets) if(std::wstring(a.name)!=L"kit.bin") install.emplace_back(a.name);
    std::ifstream file(self,std::ios::binary);
    file.exceptions(std::ios::badbit|std::ios::failbit);
    file.seekg(-static_cast<std::streamoff>(total),std::ios::end);
    Progress ui;
    if(!test)
    {
        require(SUCCEEDED(CoCreateInstance(CLSID_ProgressDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui.dialog))));
        ui.dialog->SetTitle(L"WinterTranslate");
        ui.dialog->SetLine(1,L"Instalando e verificando os arquivos…",FALSE,nullptr);
        ui.dialog->StartProgressDialog(nullptr,nullptr,PROGDLG_NORMAL|PROGDLG_NOTIME,nullptr);
    }
    GUID guid{};require(SUCCEEDED(CoCreateGuid(&guid)));
    wchar_t suffix[40];StringFromGUID2(guid,suffix,40);
    auto stage=dest/suffix;
    require(fs::create_directory(stage));
    std::vector<fs::path> placed,backups;
    try
    {
        std::vector<unsigned char> data(1024*1024);
        for(auto &a:assets)
        {
            fs::path path=stage/a.name;
            fs::create_directories(path.parent_path());
            std::ofstream out(path,std::ios::binary);
            out.exceptions(std::ios::badbit|std::ios::failbit);
            Digest digest;digest.begin();
            if(ui.dialog)ui.dialog->SetLine(2,a.name,FALSE,nullptr);
            for(uint64_t left=a.size;left;)
            {
                ULONG n=static_cast<ULONG>(std::min<uint64_t>(left,data.size()));
                file.read(reinterpret_cast<char*>(data.data()),n);
                require(!BCryptHashData(digest.hash,data.data(),n,0));
                out.write(reinterpret_cast<char*>(data.data()),n);
                left-=n;done+=n;
                if(ui.dialog){
                    if(ui.dialog->HasUserCancelled()) throw DWORD(ERROR_CANCELLED);
                    ui.dialog->SetProgress64(done,total);
                }
            }
            out.close();
            BYTE hash[32];
            require(!BCryptFinishHash(digest.hash,hash,sizeof(hash),0));
            require(std::equal(hash,hash+32,a.sha));
        }
        fs::path pt=source;
        if(pt.empty()){
            require(!test);
            pt=stage/L"whisper.pt";
            ui.dialog->SetLine(1,L"Baixando o modelo oficial do Whisper…",FALSE,nullptr);
            ui.dialog->SetLine(2,v.name,FALSE,nullptr);
            fetch(v,pt,ui);
        }
        if(ui.dialog)ui.dialog->SetLine(1,L"Verificando SHA-256 do modelo…",FALSE,nullptr);
        authenticate(pt,v,ui);
        if(ui.dialog)ui.dialog->SetLine(1,L"Preparando o modelo para Windows ML…",FALSE,nullptr);
        materialize(stage,pt,v,ui);
        auto model=fs::path(L"models")/v.key;
        for(auto &entry:fs::directory_iterator(stage/model))install.push_back(model/entry.path().filename());
        for(auto &rel:install)
        {
            auto path=dest/rel;
            fs::create_directories(path.parent_path());
            if(fs::exists(path)){
                require(fs::is_regular_file(path));
                auto old=stage/L"old"/rel;
                fs::create_directories(old.parent_path());
                fs::rename(path,old);
                backups.push_back(rel);
            }
            fs::rename(stage/rel,path);
            placed.push_back(rel);
        }
    }
    catch(...)
    {
        for(auto &rel:placed) fs::remove(dest/rel);
        for(auto &rel:backups) fs::rename(stage/L"old"/rel,dest/rel);
        fs::remove_all(stage);
        throw;
    }
    fs::remove_all(stage);
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int)
{
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool test=wcscmp(args,L"--verify-package")==0;
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr,path,32768);
    fs::path self=path;
    const wchar_t *step=L"Inicialização";
    try
    {
        if(test)
        {
            auto dir=self.parent_path()/L"verification";
            require(!fs::exists(dir));
            for(auto &v:variants){
                auto file=self.parent_path()/(std::wstring(v.key)+L".pt");
                if(fs::exists(file)){unpack(self,dir,true,v,file);return 0;}
            }
            return 3;
            return 0;
        }
        HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\WinterTranslate.Panel");
        if(!lock || GetLastError()==ERROR_ALREADY_EXISTS){
            MessageBoxW(nullptr,L"Encerre o WinterTranslate pelo ícone na bandeja antes de instalar.",L"WinterTranslate",MB_ICONINFORMATION);
            return 1;
        }
        step=L"Escolha do modelo";
        TASKDIALOGCONFIG cfg{sizeof(cfg)};
        cfg.pszWindowTitle=L"WinterTranslate · Instalação";
        cfg.pszMainInstruction=L"Qual modelo de voz deseja instalar?";
        cfg.pszContent=L"Escolha um modelo. Abra o instalador novamente para adicionar outros. Coloque o arquivo .pt oficial ao lado do instalador para usar o modo offline.\n\nSem GPU dedicada, o aplicativo pedirá confirmação antes de usar a CPU. Ela pode ser mais lenta.";
        const wchar_t *notes[]={L"Mais leve",L"Leve",L"Equilibrado",L"Maior precisão",L"Somente transcrição",L"Prioriza precisão"};
        TASKDIALOG_BUTTON choices[6]{};
        std::wstring labels[6];
        for(int i=0;i<6;i++){
            auto &v=variants[i];
            auto file=self.parent_path()/(std::wstring(v.key)+L".pt");
            labels[i]=std::wstring(v.name)+L"   ·   "+v.size+L"   ·   "+notes[i]+(fs::exists(file)?L"   (offline)":L"");
            choices[i]={100+i,labels[i].c_str()};
        }
        cfg.cRadioButtons=6;cfg.pRadioButtons=choices;cfg.nDefaultRadioButton=102;
        TASKDIALOG_BUTTON buttons[]={{IDYES,L"Avançar"},{IDCANCEL,L"Cancelar"}};
        cfg.cButtons=2;cfg.pButtons=buttons;cfg.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION;
        cfg.pszVerificationText=L"Criar atalho na área de trabalho";
        cfg.cxWidth=335;
        BOOL desktop=FALSE;
        int reply=IDCANCEL,radio=0;
        require(SUCCEEDED(TaskDialogIndirect(&cfg,&reply,&radio,&desktop)));
        if(reply!=IDYES || radio<100 || radio>=106)return 0;
        step=L"Pasta do usuário";
        auto dest=folder(FOLDERID_LocalAppData)/L"Programs"/L"WinterTranslate";
        auto &v=variants[radio-100];
        auto filename=std::wstring(v.key)+L".pt";
        auto pt=self.parent_path()/filename;
        bool offline=fs::exists(pt);
        std::wstring info=offline ? L"Instalação offline com "+filename : L"Baixar "+filename+L" ("+v.size+L") de openaipublic.azureedge.net?";
        info+=L"\n\nEspaço após instalação: aprox. "+std::to_wstring(v.installedMB)+L" MB.\nDestino: "+dest.wstring()+L"\n\nContinuar?";
        if(MessageBoxW(nullptr,info.c_str(),L"WinterTranslate",MB_YESNO|MB_ICONINFORMATION)!=IDYES)return 0;
        step=L"Download, verificação ou conversão";
        unpack(self,dest,false,v,offline?pt:fs::path{});
        auto ini=dest/L"WinterTranslate.ini";
        if(!fs::exists(ini)){ std::ofstream f(ini,std::ios::binary);f.put(char(255));f.put(char(254)); }
        WritePrivateProfileStringW(L"WinterTranslate",L"Whisper",v.key,ini.c_str());
        if(radio==104)WritePrivateProfileStringW(L"WinterTranslate",L"Target",L"Original",ini.c_str());
        auto exe=dest/L"WinterTranslate.exe";
        step=L"Criação dos atalhos";
        shortcut(exe,folder(FOLDERID_Programs)/L"WinterTranslate.lnk");
        if(desktop) shortcut(exe,folder(FOLDERID_Desktop)/L"WinterTranslate.lnk");
        CloseHandle(lock);
        if(MessageBoxW(nullptr,L"Instalação concluída. Abrir agora?",L"WinterTranslate",MB_YESNO|MB_ICONINFORMATION)==IDYES)
            ShellExecuteW(nullptr,L"open",exe.c_str(),nullptr,dest.c_str(),SW_SHOWNORMAL);
    }
    catch(DWORD error){return int(error);}
    catch(...){
        if(!test)MessageBoxW(nullptr,(std::wstring(step)+L"\n\nConfira a conexão, o espaço livre e a integridade dos arquivos.\n\nPara instalação offline, salve o arquivo .pt oficial ao lado do instalador e tente novamente.").c_str(),L"Instalação interrompida",MB_ICONERROR);
        return 2;
    }
    return 0;
}
