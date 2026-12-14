#pragma once
#include "audio.hpp"
#include <endpointvolume.h>
#include <future>

// The idle meter reads a Windows level only while the settings panel is visible.
inline ComPtr<IAudioMeterInformation> deviceMeter(const Endpoint &ep)
{
    ComPtr<IMMDevice> d;
    auto e = enumerator();
    HRESULT hr = ep.id.empty() ? e->GetDefaultAudioEndpoint(ep.playback ? eRender : eCapture, eMultimedia, &d)
                               : e->GetDevice(ep.id.c_str(), &d);
    ComPtr<IAudioMeterInformation> meter;
    if (SUCCEEDED(hr)) d->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)meter.GetAddressOf());
    return meter;
}

struct OutputSignal
{
    Endpoint endpoint;
    int peak = 0;
    int audible = 0;
    bool opened = false;
};

inline std::vector<OutputSignal> scanOutputs(std::vector<Endpoint> devices, std::atomic<bool> &cancel)
{
    std::vector<OutputSignal> signals;
    for (const auto &ep : devices)
        if (ep.playback && !ep.id.empty()) signals.push_back({ep});
    std::vector<std::thread> readers;
    std::atomic<bool> done = false;
    try
    {
        for (auto &signal : signals)
            readers.emplace_back([&signal, &done] {
                HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                if (FAILED(hr)) return;
                try
                {
                    capture(signal.endpoint, [](std::vector<float>) {}, [&](int level) {
                        signal.peak = std::max(signal.peak, level);
                        if (level > 0) ++signal.audible;
                    }, [&] { signal.opened = true; }, done);
                }
                catch (const std::exception &) {}
                CoUninitialize();
            });
        for (int i=0; i<40 && !cancel; ++i) Sleep(100);
    }
    catch (...)
    {
        done = true;
        for(auto &r : readers) r.join();
        throw;
    }
    done = true;
    for (auto &r : readers) r.join();
    std::stable_sort(signals.begin(), signals.end(), [](const auto &a, const auto &b) {
        return a.audible != b.audible ? a.audible > b.audible : a.peak > b.peak;
    });
    return signals;
}
