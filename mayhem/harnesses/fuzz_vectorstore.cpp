// Vector-store files (src/vectorstore.cpp). Byte 0: bits 0..1 = distance strategy, bit 2 = file kind.
//   kind 0: a binary .vsdb database, as `main --merge_vs OUT --vector_store FILE` and the RAG path
//           load it: CVectorStore(strategy, files) -> LoadDB, then GetRecord, Query, ExportDB.
//   kind 1: the plain-text (base64 line pairs) ingest file, as `main --build_vector_store` reads it:
//           CVectorStore(strategy, emb_len, text_emb, fn) -> FromPlainData; the embedding model is
//           replaced by a deterministic stub (the embedder is a loaded model, not file input).
// The rest of the input is the file. LoadDB failure throws std::exception (its error contract).
#include <exception>
#include "vectorstore.h"
#include "common.h"

static void stub_emb(const std::string &text, float *out)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : text) h = (h ^ c) * 16777619u;
    for (int i = 0; i < 4; i++) out[i] = (float)((h >> (8 * i)) & 0xff) / 255.0f;
}

static void exercise(CVectorStore &vs, size_t emb_len, const std::string &out)
{
    size_t n = vs.GetSize();
    if (n > 0)
    {
        std::string c, m;
        vs.GetRecord(0, c, m);
        vs.GetRecord((int64_t)n - 1, c, m);
        if (emb_len > 0 && emb_len <= (1u << 16))
        {
            text_vector q(emb_len, 0.25f);
            std::vector<int64_t> idx;
            vs.Query(q, idx, 5);
            for (auto i : idx) vs.GetRecord(i, c, m);
        }
    }
    vs.ExportDB(out.c_str());
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1) return -1;
    DistanceStrategy ds = (DistanceStrategy)(data[0] & 3);
    bool plain = (data[0] >> 2) & 1;
    const std::string &in = scratch_path("vs_in");
    const std::string &out = scratch_path("vs_out");
    if (!write_file(in, data + 1, size - 1)) return 0;
    try
    {
        if (plain)
        {
            CVectorStore vs(ds, 4, stub_emb, in.c_str());
            exercise(vs, 4, out);
        }
        else
        {
            CVectorStore vs(ds, std::vector<std::string>{in});
            // the record embedding length is the header's emb_len (size_t at offset 16, after the
            // 9-byte magic + padding), which LoadDB has just accepted
            size_t emb_len = 0;
            if (size - 1 >= 24) memcpy(&emb_len, data + 1 + 16, sizeof(emb_len));
            exercise(vs, emb_len, out);
        }
    }
    catch (const std::exception &) {}
    return 0;
}
