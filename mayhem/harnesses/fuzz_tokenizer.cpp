// Tokenizer vocabulary loading + encode/decode (src/tokenizer.cpp), as the model loaders call it with
// the tokenizer section of a model file. Input layout:
//   byte 0      processor: 0 BPEProcessor1 (sentencepiece-style), 1 BPEProcessor2 (byte-level BPE with
//               merges), 2 BPEProcessor3, 3 UnigramProcessor; bits 2..3 pick the pre-split regex set
//   bytes 1..2  n_vocab (u16, little endian)
//   bytes 3..6  length L of the vocab blob (u32, little endian)
//   next L      the vocab blob, exactly as stored in a model file
//   rest        prompt text to Encode; the ids are then Decoded
#include <exception>
#include <memory>
#include "tokenizer.h"
#include "regex_sets.h"
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace {
class MemReader : public tokenizer::DataReader
{
public:
    MemReader(const uint8_t *d, size_t n) : d(d), pos(0) { _size = (int64_t)n; }
    int64_t tell() override { return pos; }
    void seek(int64_t offset, int whence) override
    {
        int64_t base = whence == SEEK_CUR ? pos : whence == SEEK_END ? _size : 0;
        pos = base + offset;
        if (pos < 0) pos = 0;
    }
    size_t read_buffer(void *out, size_t len) override
    {
        // Past the end the bytes read as 0xff (int -1 terminates the vocab lists), so a truncated
        // blob ends the list deterministically instead of yielding stale stack bytes.
        size_t avail = pos < _size ? (size_t)(_size - pos) : 0;
        size_t n = len < avail ? len : avail;
        if (n) memcpy(out, d + pos, n);
        if (len > n) memset((char *)out + n, 0xff, len - n);
        pos += (int64_t)n;
        return n;
    }
private:
    const uint8_t *d;
    int64_t pos;
};
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 7) return -1;
    int kind = data[0] & 3;
    const auto &exprs = kRegexSets[((data[0] >> 2) & 3) % kRegexSets.size()];
    int n_vocab = data[1] | (data[2] << 8);
    uint32_t blob_len;
    memcpy(&blob_len, data + 3, 4);
    data += 7; size -= 7;
    if (blob_len > size) blob_len = (uint32_t)size;
    std::string text((const char *)data + blob_len, size - blob_len);

    std::unique_ptr<tokenizer::Processor> tp;
    switch (kind)
    {
    case 0: tp.reset(new tokenizer::BPEProcessor1()); break;
    case 1: tp.reset(new tokenizer::BPEProcessor2(exprs)); break;
    case 2: tp.reset(new tokenizer::BPEProcessor3(exprs)); break;
    default: tp.reset(new tokenizer::UnigramProcessor(0)); break;
    }
    try
    {
        MemReader reader(data, blob_len);
        tp->Load(&reader, n_vocab);
        std::vector<int> ids;
        tp->Encode(text, &ids);
        std::string out;
        tp->Decode(ids, &out);
        std::vector<std::string> pieces;
        tp->Encode(text, &pieces);
    }
    catch (const std::exception &) {}
    return 0;
}
