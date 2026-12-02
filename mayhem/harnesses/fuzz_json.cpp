// json::JSON::Load (src/JSON.h): parses the model-file meta block and per-model config JSON.
#include <system_error>
#include "JSON.h"
#include <cstdint>

static void walk(const json::JSON &j, int depth)
{
    if (depth > 64) return;
    std::error_code ec;
    switch (j.JSONType())
    {
    case json::JSON::Class::Object:
        for (auto &kv : j.ObjectRange()) walk(kv.second, depth + 1);
        break;
    case json::JSON::Class::Array:
        for (auto &v : j.ArrayRange()) walk(v, depth + 1);
        break;
    case json::JSON::Class::String: (void)j.ToString(ec); break;
    case json::JSON::Class::Floating: (void)j.ToFloat(ec); break;
    case json::JSON::Class::Integral: (void)j.ToInt(ec); break;
    case json::JSON::Class::Boolean: (void)j.ToBool(ec); break;
    default: break;
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    std::error_code ec;
    json::JSON j = json::JSON::Load(std::string((const char *)data, size), ec);
    if (ec) return 0;
    walk(j, 0);
    std::string s = j.dump();
    // round trip: re-parse what we printed
    json::JSON k = json::JSON::Load(s, ec);
    (void)k;
    return 0;
}
