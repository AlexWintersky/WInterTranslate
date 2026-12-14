#include <ATen/Context.h>
#include <ATen/Parallel.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <torch/csrc/jit/python/update_graph_executor_opt.h>
#include <torch/cuda.h>
#include <torch/script.h>
#include <vector>
#include <thread>

namespace fs = std::filesystem;
using Partial = void (*)(void *, const char *);
struct Recognizer
{
    static constexpr auto backend = torch::kCUDA;
    torch::jit::Module encoder, decoder;
    torch::Tensor languages;
    std::vector<std::string> vocab;
    int eot, sot, translate, transcribe, noTime, silence;
    explicit Recognizer(const fs::path &dir)
    {
        at::set_num_threads(1);
        if (!torch::cuda::is_available())
            throw std::runtime_error("CUDA indisponível");
        torch::jit::setGraphExecutorOptimize(false);
        std::ifstream enc(dir / L"encoder.pt",std::ios::binary), dec(dir / L"decoder.pt",std::ios::binary);
        if (!enc || !dec) throw std::runtime_error("Modelo Whisper ausente");
        encoder = torch::jit::load(enc, backend);
        decoder = torch::jit::load(dec, backend);
        std::ifstream f(dir / L"tokens.bin", std::ios::binary);
        f.exceptions(std::ios::badbit | std::ios::failbit);
        auto next = [&]() {
            int n;
            f.read((char *)&n, 4);
            return n;
        };
        eot = next();
        sot = next();
        translate = next();
        transcribe = next();
        noTime = next();
        silence = next();
        int count = next();
        if (eot < 1 || eot > 100000 || count < 1 || count > 200)
            throw std::runtime_error("Vocabulário inválido");
        std::vector<int64_t> ids(count);
        for (auto &id : ids)
            id = next();
        languages = torch::tensor(ids, torch::kLong).to(backend);
        for (int i = 0; i < eot; ++i)
        {
            int len = next();
            if (len < 0 || len > 4096)
                throw std::runtime_error("Token inválido");
            std::string s(len, '\0');
            f.read(s.data(), len);
            vocab.push_back(s);
        }
    }
    std::string run(const float *src, int n, bool english, int language, Partial emit, void *context)
    {
        c10::InferenceMode noGrad;
        auto audio = torch::zeros({480000}, torch::TensorOptions().device(backend));
        audio.slice(0, 0, n).copy_(torch::from_blob((void *)src, {n}, torch::kFloat32));
        auto encoded = encoder.forward({audio}).toTuple();
        auto logits = [&](const std::vector<int64_t> &ids) {
            auto t = torch::tensor(ids, torch::kLong).unsqueeze(0).to(backend);
            return decoder.forward({t, encoded->elements()[0], encoded->elements()[1]}).toTensor();
        };
        auto first = logits({sot});
        if (first.softmax(0)[silence].item<float>() > 0.68f)
            return {};
        int lang = language > 0 ? sot + language : languages[first.index_select(0, languages).argmax()].item<int>();
        // Multilingual Whisper reserves the token immediately after SOT for English.
        std::vector<int64_t> ids = {sot, lang, english && lang != sot + 1 ? translate : transcribe, noTime};
        std::string result;
        size_t sent = 0;
        for (int i = 0; i < 72; i++)
        {
            auto p = logits(ids).slice(0, 0, eot + 1);
            int word = p.argmax().item<int>();
            if (word == eot)
                break;
            if (ids.size() > 7 && std::all_of(ids.end() - 4, ids.end(), [&](auto id) { return id == word; }))
                break;
            ids.push_back(word);
            result += vocab[word];
            if (emit)
            {
                // Only release whole words. UTF-8 sequences may span multiple tokens.
                auto cut = result.find_last_of(" \n");
                if (cut != std::string::npos && cut > sent)
                {
                    emit(context, result.substr(sent, cut - sent).c_str());
                    sent = cut;
                }
            }
        }
        if (emit && sent < result.size())
            emit(context, result.c_str() + sent);
        return result;
    }
};
static thread_local std::string response;
extern "C" __declspec(dllexport) void *load_model(const wchar_t *path, const char **err)
{
    try
    {
        return new Recognizer(path);
    }
    catch (const std::exception &e)
    {
        response = e.what();
        *err = response.c_str();
        return nullptr;
    }
}
extern "C" __declspec(dllexport) const char *recognize_stream(void *model, const float *src, int n, int english, int *ok, int language, Partial emit, void *context)
{
    try
    {
        if (n < 1 || n > 480000)
            throw std::runtime_error("Bloco inválido");
        response = ((Recognizer *)model)->run(src, n, english, language, emit, context);
        *ok = 1;
    }
    catch (const std::exception &e)
    {
        response = e.what();
        *ok = 0;
    }
    return response.c_str();
}
extern "C" __declspec(dllexport) void unload_model(void *model)
{
    delete (Recognizer *)model;
}

extern "C" __declspec(dllexport) const char *recognize(void *model, const float *src, int n, int english, int *ok)
{
    return recognize_stream(model, src, n, english, ok, 0, nullptr, nullptr);
}
