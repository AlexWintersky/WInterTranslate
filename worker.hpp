#pragma once
#include "audio.hpp"
#include "translate.hpp"
#include "voice.hpp"
inline constexpr wchar_t gemmaEnglish[] = L"English · Gemma 4";
#ifdef WT_PUBLIC
#include "winml.hpp"
#else
struct Speech
{
    HMODULE mod = nullptr;
    void *model = nullptr;
    using Load = void *(*)(const wchar_t *, const char **);
    using Emit = void (*)(void *, const char *);
    using Run = const char *(*)(void *, const float *, int, int, int *, int, Emit, void *);
    int spoken = std::clamp(number(L"Spoken", 0), 0, 16);
    using Free = void (*)(void *);
    Run run = nullptr;
    Free release = nullptr;
    explicit Speech(W chosen=setting(L"Whisper",L"small"))
    {
        W lib =
            runtimePath(L"TorchLib", L"runtime/torch/lib", L"");
        SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        AddDllDirectory(lib.c_str());
        mod = LoadLibraryExW((base() / L"WinterSpeech.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!mod)
            throw std::runtime_error("Falha ao carregar LibTorch CUDA ou WinterSpeech.dll: " +
                                     std::to_string(GetLastError()));
        auto load = (Load)GetProcAddress(mod, "load_model");
        run = (Run)GetProcAddress(mod, "recognize_stream");
        release = (Free)GetProcAddress(mod, "unload_model");
        if (!load || !run || !release)
            throw std::runtime_error("Interface do motor incompatível");
        const char *err = "";
        model = load((base() / L"models" / chosen).c_str(), &err);
        if (!model)
            throw std::runtime_error(err);
    }
    W infer(const std::vector<float> &audio, bool english, Emit emit = nullptr, void *context = nullptr)
    {
        int ok = 0;
        auto s = run(model, audio.data(), (int)audio.size(), english, &ok, spoken, emit, context);
        if (!ok)
            throw std::runtime_error(s);
        return utf(s);
    }
    ~Speech()
    {
        if (model)
            release(model);
        if (mod)
            FreeLibrary(mod);
    }
};
#endif
// One generation per capture configuration. Ignore late output from previous audio.
inline constexpr wchar_t engineProperty[] = L"WinterTranslate.EngineRequest";
enum EngineMode : ULONG_PTR { Paused=1, Preload=2, Listening=3 };
struct EngineRequest
{
    HWND ui;
    ULONG_PTR id;
    bool current() const { return (ULONG_PTR)GetPropW(ui,engineProperty)==id; }
    void send(int type,const W &data) const
    {
        if (!current()) return;
        COPYDATASTRUCT packet{(ULONG_PTR)type, (DWORD)((data.size()+1)*sizeof(wchar_t)), (void*)data.c_str()};
        SendMessageW(ui, WM_COPYDATA, id, (LPARAM)&packet);
    }
};

struct ResidentEngine
{
    Hardware hw;
    W engine=L"CUDA", loaded;
    std::unique_ptr<Speech> recognizer;
    std::unique_ptr<VoiceFilter> voice;
    std::unique_ptr<Gemma> gemma;

    explicit ResidentEngine(bool allowCPU)
    {
#ifdef WT_PUBLIC
        if(!hw.gpu && !allowCPU) throw std::runtime_error("GPU desconectada. Inicie novamente.");
        engine=hw.gpu ? L"DirectML" : L"CPU";
#else
        if(!hw.gpu) throw std::runtime_error("Esta edição exige GPU dedicada.");
#endif
    }
    void run(EngineRequest request)
    {
        HWND ui=request.ui;
        W chosen=setting(L"Whisper",L"small");
        W target=setting(L"Target",L"English"), device=setting(L"Device");
        int spoken=std::clamp(number(L"Spoken",0),0,16);
        int filter=std::clamp(number(L"VoiceFilter",2),0,3);
        bool english=_wcsicmp(target.c_str(),L"English")==0;
        bool direct=english || target==L"Original";
#ifdef WT_PUBLIC
        if(!direct) throw std::runtime_error("Selecione Original ou English.");
#else
        if(target==gemmaEnglish) { target=L"English"; direct=spoken==1; }
        if(spoken==9 && (target==L"Português (Brasil)" || target==L"Português" || target==L"pt-BR")) direct=true;
#endif
        if(!request.current()) return;
        if(!recognizer || loaded!=chosen)
        {
            request.send(1,L"Carregando Whisper · "+engine);
            recognizer.reset();
#ifdef WT_PUBLIC
            auto next=std::make_unique<Speech>(hw,chosen);
#else
            auto next=std::make_unique<Speech>(chosen);
#endif
            request.send(1,L"Preparando reconhecimento…");
            next->infer(std::vector<float>(16000,0.f),english);
            recognizer=std::move(next);
            loaded=chosen;
        }
        if(!request.current()) return;
        Speech &speech=*recognizer;
        speech.spoken=spoken;
        if(!voice || (filter && !voice->session))
            voice=std::make_unique<VoiceFilter>(filter,hw);
        voice->strength=filter;
        voice->state.fill(0);
        voice->context.fill(0);
        voice->last=0;
        if(!direct && (!gemma || WaitForSingleObject(gemma->proc,0)!=WAIT_TIMEOUT))
        {
            request.send(1,L"Carregando Gemma 4 na GPU…");
            auto next=std::make_unique<Gemma>();
            next->start();
            gemma=std::move(next);
        }
        if(!request.current()) return;
        if((request.id & 3)==Preload)
        {
            request.send(1,L"Pronto · "+engine+(direct ? L"" : L" + Gemma 4"));
            return;
        }
        std::mutex m;
        std::condition_variable cv;
        std::vector<std::vector<float>> queue;
        std::string error;
        bool ready = false;
        Endpoint ep{device, L"", number(L"Playback", 1) != 0};
        std::atomic<bool> done = false;
        struct StopCapture
        {
            const std::atomic<bool> &done;
            const EngineRequest &request;
            operator bool() const { return done || !request.current(); }
        } cancelled{done,request};
        std::thread receiver([&] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            try
            {
                capture(
                    ep,
                    [&](std::vector<float> block) {
                        std::lock_guard lock(m);
                        if (queue.size() >= 4)
                            queue.erase(queue.begin());
                        queue.push_back(std::move(block));
                        cv.notify_one();
                    },
                    [&](int level) { PostMessageW(ui, WM_APP + 2, level, request.id); },
                    [&] {
                        std::lock_guard lock(m);
                        ready = true;
                        cv.notify_one();
                    },
                    cancelled);
            }
            catch (const std::exception &e)
            {
                std::lock_guard lock(m);
                error = e.what();
                cv.notify_one();
            }
            CoUninitialize();
        });
        struct JoinCapture
        {
            std::atomic<bool> &done;
            std::thread &thread;
            ~JoinCapture()
            {
                done = true;
                if (thread.joinable())
                    thread.join();
            }
        } guard{done, receiver};
        {
            std::unique_lock lock(m);
            while (!ready && error.empty() && request.current())
                cv.wait_for(lock, std::chrono::milliseconds(50));
            if (!request.current()) return;
            if (!error.empty())
                throw std::runtime_error(error);
        }
        request.send(1, L"Ouvindo · "+engine+(direct ? L"" : L" + Gemma 4"));
        for (;;)
        {
            std::vector<float> block;
            {
                std::unique_lock lock(m);
                cv.wait_for(lock, std::chrono::milliseconds(50), [&] { return !queue.empty() || !error.empty(); });
                if (!error.empty())
                    throw std::runtime_error(error);
                if (!request.current()) return;
                if (queue.empty()) continue;
                block = std::move(queue.front());
                queue.erase(queue.begin());
            }
            if (!voice->accept(block) || !request.current()) continue;
            if (direct)
            {
                speech.infer(block, english, [](void *ctx, const char *part) {
                    static_cast<EngineRequest *>(ctx)->send(4, utf(part));
                }, &request);
                request.send(5, L"");
                continue;
            }
            W out = speech.infer(block, false);
            if (!request.current() || out.find_first_not_of(L" \r\n\t") == W::npos)
                continue;
            out = gemma->translate(out, target, speech.spoken);
            if (!out.empty()) request.send(2, out);
        }
    }
};

inline int worker(HWND ui, bool allowCPU=false)
{
    ULONG_PTR id=(ULONG_PTR)GetPropW(ui,engineProperty);
    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        ResidentEngine engine(allowCPU);
        while(id)
        {
            EngineRequest request{ui,id};
            try
            {
                if((id & 3)!=Paused) engine.run(request);
            }
            catch(const std::exception &e) { request.send(3,utf(e.what())); }
            catch(const winrt::hresult_error &e) { request.send(3,W(L"Falha no dispositivo ou modelo. ")+e.message().c_str()); }
            catch(...) { request.send(3,L"Erro no motor de tradução"); }
            while(request.current()) Sleep(50);
            id=(ULONG_PTR)GetPropW(ui,engineProperty);
        }
        return 0;
    }
    catch(const std::exception &e) { EngineRequest{ui,id}.send(3,utf(e.what())); }
    catch(...) { EngineRequest{ui,id}.send(3,L"Falha ao inicializar o motor"); }
    return 2;
}
