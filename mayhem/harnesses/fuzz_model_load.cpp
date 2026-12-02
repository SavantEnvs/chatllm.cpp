// Full model load, as `main -m FILE` / chatllm_start() construct it: chatllm::Pipeline(path, args)
// -> ModelFactory::load -> the per-model loaders in models/*.cpp (config structs, extra JSON config),
// the tokenizer Load from the file's tokenizer section, and ModelLoader::read_tensor shape checks.
// If a model loads, its tokenizer encodes a fixed prompt. Malformed files throw std::exception
// (CHATLLM_CHECK), the library's error contract. Context length and threads are capped so a load
// costs what a tiny model costs; the file still decides every size it declares.
#include <exception>
#include "chat.h"
#include "backend.h"
#include "common.h"
#include "ggml.h"

static void quiet_log(enum ggml_log_level, const char *, void *) {}

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    setenv("GGML_NO_BACKTRACE", "1", 0);   // ggml_abort would otherwise fork gdb for a backtrace
    ggml_log_set(quiet_log, nullptr);
    chatllm::ComputeManager::init("");     // CPU backend, once per process (read-only afterwards)
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const std::string &path = scratch_path("load");
    if (!write_file(path, data, size)) return 0;
    try
    {
        chatllm::ModelObject::extra_args args(64, "", false, 1, 16, "f16");
        chatllm::Pipeline pipeline(path, args);
        if (pipeline.is_loaded() && pipeline.tokenizer)
        {
            std::vector<int> ids = pipeline.tokenizer->encode("Hello, world! 123");
            (void)ids;
        }
    }
    catch (const std::exception &) {}
    return 0;
}
