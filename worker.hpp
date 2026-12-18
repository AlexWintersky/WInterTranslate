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
    Speech()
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
        model = load((base() / L"models" / setting(L"Whisper", L"small")).c_str(), &err);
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
inline void notify(HWND ui, int type, const W &data)
{
    COPYDATASTRUCT packet{(ULONG_PTR)type, (DWORD)((data.size() + 1) * sizeof(wchar_t)), (void *)data.c_str()};
    SendMessageW(ui, WM_COPYDATA, 0, (LPARAM)&packet);
}
inline int worker(HWND ui, bool allowCPU=false)
{
    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        W target = setting(L"Target", L"English"), device = setting(L"Device");
        bool english = _wcsicmp(target.c_str(), L"English") == 0;
        bool direct = english || target == L"Original";
#ifndef WT_PUBLIC
        if (target == gemmaEnglish)
        {
            target = L"English";
            direct = number(L"Spoken", 0) == 1;
        }
        // If the user already selected Portuguese audio, keep the actual words.
        if (number(L"Spoken", 0) == 9 && (target == L"Português (Brasil)" ||
            target == L"Português" || target == L"pt-BR")) direct = true;
#endif
        W engine=L"CUDA";
        int filter=std::clamp(number(L"VoiceFilter",2),0,3);
#ifdef WT_PUBLIC
        Hardware hw;
        if(!hw.gpu && !allowCPU) throw std::runtime_error("GPU desconectada. Inicie novamente.");
        engine=hw.gpu ? L"DirectML" : L"CPU";
        if(!direct) throw std::runtime_error("Selecione Original ou English.");
#endif
        notify(ui,1,L"Carregando Whisper · "+engine);
#ifdef WT_PUBLIC
        VoiceFilter voice(filter,hw);
#else
        Hardware hw;
        if(!hw.gpu)throw std::runtime_error("Esta edição exige GPU dedicada.");
        VoiceFilter voice(filter,hw);
#endif
#ifdef WT_PUBLIC
        Speech speech(std::move(hw));
#else
        Speech speech;
#endif
        notify(ui, 1, L"Preparando reconhecimento…");
        speech.infer(std::vector<float>(16000, 0.f), english);
        Gemma gemma;
        if (!direct)
        {
            notify(ui, 1, L"Carregando Gemma 4 na GPU…");
            gemma.start();
        }

        std::mutex m;
        std::condition_variable cv;
        std::vector<std::vector<float>> queue;
        std::string error;
        bool ready = false;
        Endpoint ep{device, L"", number(L"Playback", 1) != 0};
        std::atomic<bool> done = false;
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
                    [&](int level) { PostMessageW(ui, WM_APP + 2, level, 0); },
                    [&] {
                        std::lock_guard lock(m);
                        ready = true;
                        cv.notify_one();
                    },
                    done);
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
            cv.wait(lock, [&] { return ready || !error.empty(); });
            if (!error.empty())
                throw std::runtime_error(error);
        }
        notify(ui, 1, L"Ouvindo · "+engine+(direct ? L"" : L" + Gemma 4"));
        for (;;)
        {
            std::vector<float> block;
            {
                std::unique_lock lock(m);
                cv.wait(lock, [&] { return !queue.empty() || !error.empty(); });
                if (!error.empty())
                    throw std::runtime_error(error);
                block = std::move(queue.front());
                queue.erase(queue.begin());
            }
            if (!voice.accept(block)) continue;
            if (direct)
            {
                speech.infer(block, english, [](void *ctx, const char *part) {
                    notify((HWND)ctx, 4, utf(part));
                }, ui);
                notify(ui, 5, L"");
                continue;
            }
            W out = speech.infer(block, false);
            if (out.find_first_not_of(L" \r\n\t") == W::npos)
                continue;
            out = gemma.translate(out, target, speech.spoken);
            if (!out.empty()) notify(ui, 2, out);
        }
    }
    catch (const std::exception &e)
    {
        notify(ui, 3, utf(e.what()));
    }
    catch (const winrt::hresult_error &e)
    {
        notify(ui, 3, W(L"Falha no dispositivo ou modelo. ")+e.message().c_str());
    }
    catch (...)
    {
        notify(ui, 3, L"Erro no motor de tradução");
    }
    return 2;
}
