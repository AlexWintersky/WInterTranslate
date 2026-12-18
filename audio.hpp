#pragma once
#include "common.hpp"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <cmath>
#include <functiondiscoverykeys_devpkey.h>
#include <ksmedia.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
struct Endpoint
{
    std::wstring id, label;
    bool playback;
};
inline void check(HRESULT hr, const char *msg)
{
    if (FAILED(hr))
        throw std::runtime_error(std::string(msg) + " (" + std::to_string((unsigned)hr) + ")");
}
inline ComPtr<IMMDeviceEnumerator> enumerator()
{
    ComPtr<IMMDeviceEnumerator> e;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)), "WASAPI indisponível");
    return e;
}
inline std::vector<Endpoint> endpoints()
{
    auto e = enumerator();
    std::vector<Endpoint> list = {{L"", L"Saída padrão do Windows", true}};
    for (auto flow : {eRender, eCapture})
    {
        ComPtr<IMMDeviceCollection> coll;
        check(e->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &coll), "Enumerar dispositivos");
        UINT count = 0;
        coll->GetCount(&count);
        for (UINT i = 0; i < count; i++)
        {
            ComPtr<IMMDevice> dev;
            ComPtr<IPropertyStore> props;
            LPWSTR id = nullptr;
            if (FAILED(coll->Item(i, &dev)) || FAILED(dev->OpenPropertyStore(STGM_READ, &props)) ||
                FAILED(dev->GetId(&id)))
                continue;
            PROPVARIANT val;
            PropVariantInit(&val);
            if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &val)) && val.vt == VT_LPWSTR)
                list.push_back({id, std::wstring(flow == eRender ? L"Saída  ·  " : L"Entrada  ·  ") + val.pwszVal,
                                flow == eRender});
            CoTaskMemFree(id);
            PropVariantClear(&val);
        }
    }
    return list;
}
// At the time limit, look back for a quiet boundary. Keep the remainder
// for the next block so no speech is duplicated or discarded.
inline size_t subtitleBoundary(const std::vector<float> &audio, int minimum)
{
    constexpr int frame = 320;
    int end = (int)audio.size();
    int begin = std::max({minimum, end * 3 / 4, end - 16000, frame});
    float best = 0.000006f;
    int cut = end;
    for (int i = end - frame; i >= begin; i -= frame)
    {
        float power = 0;
        for (int j = i - frame; j < i + frame; ++j)
            power += audio[j] * audio[j];
        power /= 2 * frame;
        if (power < best)
        {
            best = power;
            cut = i;
        }
    }
    return cut;
}
template <class Submit, class Meter, class Ready>
void capture(const Endpoint &ep, Submit submit, Meter meter, Ready ready, const std::atomic<bool> &done)
{
    auto e = enumerator();
    ComPtr<IMMDevice> dev;
    check(ep.id.empty() ? e->GetDefaultAudioEndpoint(ep.playback ? eRender : eCapture, eMultimedia, &dev)
                        : e->GetDevice(ep.id.c_str(), &dev),
          "Canal de áudio indisponível");
    ComPtr<IAudioClient> client;
    check(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)client.GetAddressOf()), "Abrir canal");
    WAVEFORMATEX *fmt = nullptr;
    check(client->GetMixFormat(&fmt), "Obter formato");
    auto cleanup = std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)>(fmt, CoTaskMemFree);
    auto tag = fmt->wFormatTag;
    if (tag == WAVE_FORMAT_EXTENSIBLE)
        tag = (WORD)((WAVEFORMATEXTENSIBLE *)fmt)->SubFormat.Data1;
    bool fp = tag == WAVE_FORMAT_IEEE_FLOAT && fmt->wBitsPerSample == 32;
    int bytes = fmt->wBitsPerSample / 8, channels = fmt->nChannels;
    if (!fp && (tag != WAVE_FORMAT_PCM || (bytes != 2 && bytes != 3 && bytes != 4)))
        throw std::runtime_error("Formato WASAPI incompatível");
    HRESULT opened = client->Initialize(AUDCLNT_SHAREMODE_SHARED, ep.playback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0,
                                        1000000, 0, fmt, nullptr);
    if (opened == E_ACCESSDENIED && !ep.playback)
        throw std::runtime_error("Windows negou acesso à entrada de áudio.");
    check(opened, "Iniciar captura compartilhada");
    ComPtr<IAudioCaptureClient> stream;
    check(client->GetService(IID_PPV_ARGS(&stream)), "Serviço de captura");
    check(client->Start(), "Iniciar canal");
    ready();
    const int minimum = std::clamp(number(L"MinAudioMs", 400), 100, 8000) * 16;
    const int maximum = std::clamp(number(L"MaxAudioMs", 2000), minimum / 16, 8000) * 16;
    const int silence = std::clamp(number(L"SilenceMs", 300), 60, 3000) / 20;
    std::vector<float> speech, frame, pre;
    int quiet = 0;
    double phase = 0, total = 0;
    int accumulated = 0;
    auto process = [&](float sample) {
        frame.push_back(sample);
        if (frame.size() < 320)
            return;
        float power = 0;
        for (float x : frame)
            power += x * x;
        bool voiced = power / frame.size() > 0.000006f;
        if (voiced || !speech.empty())
        {
            if (speech.empty())
                speech.swap(pre);
            speech.insert(speech.end(), frame.begin(), frame.end());
            quiet = voiced ? 0 : quiet + 1;
            if ((quiet >= silence && (int)speech.size() >= minimum) || (int)speech.size() >= maximum)
            {
                size_t cut = quiet >= silence ? speech.size() : subtitleBoundary(speech, minimum);
                std::vector<float> next(speech.begin() + cut, speech.end());
                speech.resize(cut);
                submit(std::move(speech));
                speech = std::move(next);
                pre.clear();
                quiet = std::min(quiet, (int)speech.size() / 320);
            }
        }
        else
        {
            pre.insert(pre.end(), frame.begin(), frame.end());
            if (pre.size() > 2560)
                pre.erase(pre.begin(), pre.begin() + 320);
        }
        frame.clear();
    };
    ULONGLONG last = GetTickCount64();
    bool flushed = false;
    float peak = 0;
    ULONGLONG meterTick = 0;
    while (!done)
    {
        if (GetTickCount64() - meterTick >= 55)
        {
            int level = (int)std::lround((60 + 20 * std::log10(std::max(peak, 0.001f))) * 100 / 60);
            meter(std::clamp(level, 0, 100));
            peak = 0;
            meterTick = GetTickCount64();
        }
        UINT size = 0;
        check(stream->GetNextPacketSize(&size), "Canal desconectado");
        if (!size)
        {
            if (!flushed && GetTickCount64() - last > 40)
            {
                for (int i = 0; i < 320; i++)
                    process(0);
                last += 20;
                flushed = speech.empty();
            }
            Sleep(7);
            continue;
        }
        last = GetTickCount64();
        flushed = false;
        BYTE *data;
        UINT frames;
        DWORD flags;
        check(stream->GetBuffer(&data, &frames, &flags, nullptr, nullptr), "Ler áudio");
        for (UINT i = 0; i < frames; i++)
        {
            float sum = 0;
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT))
                for (int c = 0; c < channels; c++)
                {
                    BYTE *p = data + i * fmt->nBlockAlign + c * bytes;
                    if (fp)
                    {
                        float v;
                        memcpy(&v, p, 4);
                        sum += v;
                        peak = std::max(peak, std::abs(v));
                    }
                    else
                    {
                        int32_t v = 0;
                        memcpy((BYTE *)&v + (4 - bytes), p, bytes);
                        float sample = v / 2147483648.f;
                        sum += sample;
                        peak = std::max(peak, std::abs(sample));
                    }
                }
            total += sum / channels;
            accumulated++;
            phase += 16000;
            while (phase >= fmt->nSamplesPerSec)
            {
                process(float(total / accumulated));
                phase -= fmt->nSamplesPerSec;
            }
            if (phase < 16000)
            {
                total = 0;
                accumulated = 0;
            }
        }
        check(stream->ReleaseBuffer(frames), "Liberar áudio");
    }
}

