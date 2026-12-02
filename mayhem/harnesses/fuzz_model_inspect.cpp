// Model-file inspection: the same calls as chatllm_inspect_model() (src/main.cpp) / `main -m FILE --show`.
// Reaches load_file_header (ggml/ggmm magic, GGMM header, embedded JSON meta), BaseConfig, and the
// tensor directory (ModelLoader::load_all_tensors for ggmm; the per-model loaders for legacy ggml).
// Malformed files make the library throw std::exception (CHATLLM_CHECK) -- that is its error contract.
#include <exception>
#include "chat.h"
#include "common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    setenv("GGML_NO_BACKTRACE", "1", 0);   // ggml_abort would otherwise fork gdb for a backtrace
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const std::string &path = scratch_path("model");
    if (!write_file(path, data, size)) return 0;
    try
    {
        chatllm::ModelLoader loader(path);
        std::string info = chatllm::ModelFactory::load_info(loader);
        std::string tensors = chatllm::ModelFactory::show_tensors(loader);
        (void)info; (void)tensors;
    }
    catch (const std::exception &) {}
    return 0;
}
