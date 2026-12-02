// src/unicode.cpp: UTF-8 decoding, NFD normalization and the regex pre-split that every BPE
// tokenizer runs on prompt text. Byte 0 picks one of the regex sets the models use; the rest is text.
// Invalid UTF-8 makes unicode_cpt_from_utf8 throw std::invalid_argument (its documented contract).
#include <exception>
#include "unicode.h"
#include "regex_sets.h"
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1) return -1;
    const auto &exprs = kRegexSets[data[0] % kRegexSets.size()];
    std::string text((const char *)data + 1, size - 1);
    try
    {
        auto cpts = unicode_cpts_from_utf8(text);
        auto nfd = unicode_cpts_normalize_nfd(cpts);
        std::string back = unicode_cpts_to_utf8(nfd);
        for (auto c : cpts) { (void)unicode_cpt_flags(c); (void)unicode_tolower(c); }
        auto words = unicode_regex_split(text, exprs);
        auto bytes = unicode_byte_encoding_process(words);
        for (auto &w : bytes)
            for (size_t off = 0; off < w.size();)
                (void)unicode_utf8_to_byte(unicode_cpt_to_utf8(unicode_cpt_from_utf8(w, off)));
    }
    catch (const std::exception &) {}
    return 0;
}
