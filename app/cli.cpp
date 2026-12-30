#include "cli.h"
#include <charconv>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace diag {
const char* usage() {
    return "v4l2_diag probe --device PATH\n"
           "v4l2_diag run --device PATH [--width 640 --height 480 --fps 30 --buffers 4]\n"
           "  [--duration 120] [--timeout-ms 2000] [--out DIR]\n"
           "  [--mode baseline | --mode hold --hold-ms N | --mode skip --skip-every N]\n";
}
static u32 positive(const std::string& s) {
    u32 value = 0;
    auto end = s.data() + s.size();
    auto r = std::from_chars(s.data(), end, value);
    if (r.ec != std::errc{} || r.ptr != end || !value)
        throw std::invalid_argument("expected positive uint32: " + s);
    return value;
}
Command parse(const std::vector<std::string>& a, CaptureConfig& c) {
    if (a.empty())
        throw std::invalid_argument("missing command");
    if (a.size() == 1 && (a[0] == "-h" || a[0] == "--help"))
        return Command::help;
    bool probe = a[0] == "probe";
    if (!probe && a[0] != "run")
        throw std::invalid_argument("unknown command");
    std::set<std::string> seen;
    for (size_t i = 1; i < a.size(); i += 2) {
        const auto& key = a[i];
        if (key == "--help" || key == "-h")
            return Command::help;
        if (!seen.insert(key).second || i + 1 >= a.size() || a[i + 1].empty() ||
            a[i + 1].rfind("--", 0) == 0 || (probe && key != "--device"))
            throw std::invalid_argument("unexpected, duplicate or incomplete: " + key);
        const auto& v = a[i + 1];
        if (key == "--device")
            c.device = v;
        else if (key == "--out")
            c.out = v;
        else if (key == "--mode")
            c.mode = v;
        else if (key == "--width")
            c.width = positive(v);
        else if (key == "--height")
            c.height = positive(v);
        else if (key == "--fps")
            c.fps = positive(v);
        else if (key == "--buffers")
            c.buffers = positive(v);
        else if (key == "--duration")
            c.duration = positive(v);
        else if (key == "--timeout-ms")
            c.timeout_ms = positive(v);
        else if (key == "--hold-ms")
            c.hold_ms = positive(v);
        else if (key == "--skip-every")
            c.skip_every = positive(v);
        else
            throw std::invalid_argument("unknown option: " + key);
    }
    if (c.device.empty())
        throw std::invalid_argument("--device required");
    if (probe)
        return Command::probe;
    if (c.buffers < 2 || c.width > UINT32_MAX / 2 ||
        (c.mode != "baseline" && c.mode != "hold" && c.mode != "skip") ||
        ((c.mode == "hold") != bool(c.hold_ms)) || ((c.mode == "skip") != bool(c.skip_every)))
        throw std::invalid_argument("bad mode parameters, width or buffers");
    if (c.out.empty()) {
        auto home = std::getenv("HOME");
        if (!home || !*home)
            throw std::invalid_argument("set --out or HOME");
        c.out = std::string(home) + "/v4l2-runs";
    }
    return Command::run;
}
} // namespace diag
