#pragma once
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt::Windows::Data::Json;
struct HttpHandle
{
    HINTERNET h = nullptr;
    ~HttpHandle()
    {
        if (h)
            WinHttpCloseHandle(h);
    }
    operator HINTERNET() const
    {
        return h;
    }
};
struct Gemma
{
    HANDLE proc = nullptr, job = nullptr;
    int port = 0;
    W secret;
    HttpHandle session;
    std::string call(const wchar_t *route, const std::string &data)
    {
        HttpHandle conn{WinHttpConnect(session, L"127.0.0.1", (INTERNET_PORT)port, 0)};
        HttpHandle req{WinHttpOpenRequest(conn, data.empty() ? L"GET" : L"POST", route, nullptr, nullptr, nullptr, 0)};
        W hdr = L"Content-Type: application/json\r\nAuthorization: Bearer " + secret + L"\r\n";
        if (!req.h ||
            !WinHttpSendRequest(req, hdr.c_str(), -1, (void *)data.data(), (DWORD)data.size(), (DWORD)data.size(), 0) ||
            !WinHttpReceiveResponse(req, nullptr))
            throw std::runtime_error("Motor Gemma indisponível");
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size,
                            nullptr);
        if (status != 200)
            throw std::runtime_error("Gemma HTTP " + std::to_string(status));
        std::string result;
        char buf[4096];
        DWORD n;
        while (WinHttpReadData(req, buf, sizeof(buf), &n) && n)
        {
            result.append(buf, n);
            if (result.size() > 200000)
                throw std::runtime_error("Resposta inválida");
        }
        return result;
    }
    ~Gemma()
    {
        if (job)
            CloseHandle(job);
        if (proc)
            CloseHandle(proc);
    }
    void start()
    {
        W model = runtimePath(L"Gemma", L"models/gemma-4-E4B-it-Q4_K_S.gguf",
                              L"");
        fs::path exe = runtimePath(L"Llama", L"runtime/llama/llama-server.exe",
                                   L"");
        if (!fs::exists(model) || !fs::exists(exe))
            throw std::runtime_error("Gemma 4 ou llama.cpp ausente. Confira os caminhos no INI.");
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int len = sizeof(addr);
        if (bind(s, (sockaddr *)&addr, len) || getsockname(s, (sockaddr *)&addr, &len))
        {
            closesocket(s);
            throw std::runtime_error("Porta local indisponível");
        }
        port = ntohs(addr.sin_port);
        closesocket(s);
        WSACleanup();
        GUID guid;
        CoCreateGuid(&guid);
        wchar_t id[40];
        StringFromGUID2(guid, id, 40);
        secret = id;
        session.h = WinHttpOpen(L"WinterTranslate", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
        WinHttpSetTimeouts(session, 1000, 500, 3000, 20000);
        job = makeJob();
        proc = launch(exe,
                      L"-m \"" + model + L"\" --offline --host 127.0.0.1 --port " + std::to_wstring(port) +
                          L" --api-key " + secret +
                          L" --device CUDA0 --gpu-layers all --fit off -c 2048 --parallel 1 --no-webui --jinja "
                          L"--reasoning-budget 0",
                      job);
        for (int i = 0; i < 300; i++)
        {
            if (WaitForSingleObject(proc, 0) != WAIT_TIMEOUT)
                throw std::runtime_error("Gemma 4 encerrou ao carregar na GPU");
            try
            {
                call(L"/health", {});
                return;
            }
            catch (...)
            {
                Sleep(300);
            }
        }
        throw std::runtime_error("Tempo esgotado ao carregar Gemma 4");
    }
    W translate(const W &transcript, const W &target)
    {
        JsonObject request, msg;
        JsonArray messages;
        msg.SetNamedValue(L"role", JsonValue::CreateStringValue(L"user"));
        msg.SetNamedValue(L"content",
                          JsonValue::CreateStringValue(
                              L"Translate this subtitle into " + target +
                              L". Return only the translated subtitle, without commentary. Preserve names.\n\n" +
                              transcript));
        messages.Append(msg);
        request.SetNamedValue(L"messages", messages);
        request.SetNamedValue(L"temperature", JsonValue::CreateNumberValue(0));
        request.SetNamedValue(L"max_tokens", JsonValue::CreateNumberValue(180));
        auto json = JsonObject::Parse(utf(call(L"/v1/chat/completions", bytes(W(request.Stringify())))));
        return W(json.GetNamedArray(L"choices").GetObjectAt(0).GetNamedObject(L"message").GetNamedString(L"content"));
    }
};
