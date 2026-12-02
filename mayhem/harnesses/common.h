// Shared helpers for the chatllm.cpp harnesses.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

// Write the input to a private scratch file (the library's public entry points take a path).
// The file is reused per process and rewritten for every input, so no state carries over.
static inline const std::string &scratch_path(const char *tag)
{
    static std::string path;
    if (path.empty())
    {
        const char *tmp = getenv("TMPDIR");
        if (!tmp || !*tmp) tmp = "/tmp";
        path = std::string(tmp) + "/chatllm_" + tag + "_XXXXXX";
        int fd = mkstemp(path.data());
        if (fd < 0) abort();
        close(fd);
    }
    return path;
}

static inline bool write_file(const std::string &path, const uint8_t *data, size_t size)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = size == 0 || fwrite(data, 1, size, f) == size;
    fclose(f);
    return ok;
}
