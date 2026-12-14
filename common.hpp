#pragma once
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
namespace fs = std::filesystem;
using W = std::wstring;
inline fs::path base()
{
    wchar_t buf[32768];
    GetModuleFileNameW(nullptr, buf, 32768);
    return fs::path(buf).parent_path();
}
inline W utf(const std::string &s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    W w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
inline std::string bytes(const W &w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
inline W setting(const wchar_t *key, const wchar_t *def = L"")
{
    wchar_t b[8192];
    GetPrivateProfileStringW(L"WinterTranslate", key, def, b, 8192, (base() / L"WinterTranslate.ini").c_str());
    return b;
}
inline int number(const wchar_t *key, int def)
{
    return _wtoi(setting(key, std::to_wstring(def).c_str()).c_str());
}
inline void save(const wchar_t *key, const W &val)
{
    auto p = base() / L"WinterTranslate.ini";
    if (!fs::exists(p))
    {
        std::ofstream f(p, std::ios::binary);
        f.put((char)0xff);
        f.put((char)0xfe);
    }
    WritePrivateProfileStringW(L"WinterTranslate", key, val.c_str(), p.c_str());
}
inline void save(const wchar_t *k, int v)
{
    save(k, std::to_wstring(v));
}
inline W runtimePath(const wchar_t *key, const fs::path &relative, const wchar_t *installed)
{
    auto configured = setting(key);
    if (!configured.empty())
        return configured;
    auto local = base() / relative;
    return fs::exists(local) ? local.wstring() : W(installed);
}
inline HANDLE launch(const fs::path &exe, W args, HANDLE job = nullptr)
{
    STARTUPINFO si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    W cmd = L"\"" + exe.wstring() + L"\" " + args;
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                        exe.parent_path().c_str(), &si, &pi))
        throw std::runtime_error("Falha ao abrir executável local: " + bytes(exe.wstring()));
    if (job && !AssignProcessToJobObject(job, pi.hProcess))
    {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        throw std::runtime_error("Falha no gerenciamento do processo");
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}
inline HANDLE makeJob()
{
    HANDLE j = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION i{};
    i.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!j || !SetInformationJobObject(j, JobObjectExtendedLimitInformation, &i, sizeof(i)))
        throw std::runtime_error("Falha ao criar grupo de processos");
    return j;
}

