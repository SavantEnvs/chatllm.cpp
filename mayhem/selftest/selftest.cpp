// Known-answer functional tests for the chatllm.cpp parsers the harnesses fuzz (no model weights
// needed): JSON.h, src/unicode.cpp (UTF-8, NFD, regex pre-split) and src/vectorstore.cpp (base64,
// plain-text ingest, .vsdb export/load, query). Prints one "PASS <name>" / "FAIL <name>" per test and
// a final "SUMMARY passed=<p> failed=<f>" line; exit status 0 iff all passed.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <system_error>
#include <unistd.h>
#include "JSON.h"
#include "unicode.h"
#include "vectorstore.h"
#include "basics.h"

static int passed = 0, failed = 0;
static void check(const char *name, bool ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    (ok ? passed : failed)++;
}

static std::string join(const std::vector<std::string> &v)
{
    std::string s;
    for (auto &x : v) s += "[" + x + "]";
    return s;
}

static void test_json()
{
    std::error_code ec;
    auto j = json::JSON::Load("{\"model_name\": \"Qwen\", \"n\": [1, 2.5, true, null, \"a\\\"b\\n\"], \"x\": -42}", ec);
    check("json.parse_ok", !ec);
    check("json.string", j["model_name"].ToString() == "Qwen");
    check("json.int", j["x"].ToInt() == -42);
    check("json.array_len", j["n"].length() == 5);
    check("json.float", j["n"][1].ToFloat() == 2.5);
    check("json.bool", j["n"][2].ToBool() == true);
    // JSON.h keeps string escapes verbatim (it does not unescape)
    check("json.escape_verbatim", j["n"][4].ToString() == "a\\\"b\\n");
    check("json.missing_key", !j.hasKey("nope"));
    auto k = json::JSON::Load(j.dump(), ec);
    check("json.roundtrip", !ec && k["model_name"].ToString() == "Qwen" && k["n"][1].ToFloat() == 2.5);
    json::JSON::Load("{\"a\": [1, 2", ec);
    check("json.reject_truncated", (bool)ec);
}

static void test_unicode()
{
    auto cpts = unicode_cpts_from_utf8("a\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80");
    check("unicode.decode", cpts == std::vector<uint32_t>({0x61, 0xe9, 0x4e2d, 0x1f600}));
    check("unicode.encode", unicode_cpts_to_utf8(cpts) == "a\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80");
    auto nfd = unicode_cpts_normalize_nfd({0xe9});
    check("unicode.nfd", nfd.size() == 1 && nfd[0] == 0x65);
    check("unicode.flags_letter", unicode_cpt_flags((uint32_t)'Q').is_letter);
    check("unicode.flags_number", unicode_cpt_flags((uint32_t)'7').is_number);
    check("unicode.tolower", unicode_tolower('Q') == 'q');
    check("unicode.cjk", is_cpt_cjk(0x4e2d) && !is_cpt_cjk('a'));
    bool threw = false;
    try { unicode_cpts_from_utf8("\xff"); } catch (...) { threw = true; }
    check("unicode.reject_invalid", threw);
    const std::vector<std::string> llama3 = {
        "(?:'[sS]|'[tT]|'[rR][eE]|'[vV][eE]|'[mM]|'[lL][lL]|'[dD])|[^\\r\\n\\p{L}\\p{N}]?\\p{L}+|\\p{N}{1,3}| ?[^\\s\\p{L}\\p{N}]+[\\r\\n]*|\\s*[\\r\\n]+|\\s+(?!\\S)|\\s+",
    };
    auto words = unicode_regex_split("Hello world, it's 12345!", llama3);
    check("unicode.split_llama3", join(words) == "[Hello][ world][,][ it]['s][ ][123][45][!]");
    auto bytes = unicode_byte_encoding_process({" a"});
    check("unicode.byte_encoding", bytes.size() == 1 && bytes[0] == "\xc4\xa0" "a");
    check("unicode.byte_roundtrip", unicode_utf8_to_byte(unicode_byte_to_utf8(0x20)) == 0x20);
}

static void emb4(const std::string &text, float *out)
{
    for (int i = 0; i < 4; i++) out[i] = 0.0f;
    out[text.size() % 4] = 1.0f;
}

static void test_vectorstore()
{
    check("base64.encode", base64::encode("hello", 5, false) == "aGVsbG8=");
    std::string s;
    base64::decode_to_utf8("d29ybGQ=", s);
    check("base64.decode", s == "world");

    char dir[] = "/tmp/chatllm_selftest_XXXXXX";
    if (!mkdtemp(dir)) { check("vs.tmpdir", false); return; }
    std::string txt = std::string(dir) + "/in.txt", db = std::string(dir) + "/out.vsdb";
    FILE *f = fopen(txt.c_str(), "w");
    // records: "abcd"(len 4 -> dim 0), "x"(1), "yz"(2)
    fprintf(f, "%s\n%s\n%s\n%s\n%s\n%s\n",
        base64::encode_utf8("abcd").c_str(), base64::encode_utf8("m0").c_str(),
        base64::encode_utf8("x").c_str(), base64::encode_utf8("m1").c_str(),
        base64::encode_utf8("yz").c_str(), base64::encode_utf8("m2").c_str());
    fclose(f);
    {
        CVectorStore vs(EuclideanDistance, 4, emb4, txt.c_str());
        check("vs.ingest_size", vs.GetSize() == 3);
        vs.ExportDB(db.c_str());
    }
    CVectorStore loaded(EuclideanDistance, std::vector<std::string>{db});
    check("vs.load_size", loaded.GetSize() == 3);
    std::string c, m;
    loaded.GetRecord(2, c, m);
    check("vs.record", c == "yz" && m == "m2");
    std::vector<int64_t> idx;
    loaded.Query({0.0f, 1.0f, 0.0f, 0.0f}, idx, 2);
    check("vs.query_nearest", idx.size() == 2 && idx[0] == 1);
    bool threw = false;
    FILE *g = fopen(db.c_str(), "r+b"); fputc('X', g); fclose(g);
    try { CVectorStore bad(EuclideanDistance, std::vector<std::string>{db}); } catch (...) { threw = true; }
    check("vs.reject_bad_magic", threw);
    unlink(txt.c_str()); unlink(db.c_str()); rmdir(dir);
}

int main()
{
    test_json();
    test_unicode();
    test_vectorstore();
    printf("SUMMARY passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
