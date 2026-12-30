#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <ctime>
#include <linux/videodev2.h>

namespace diag {
using u32 = std::uint32_t;
using Count = std::uint64_t;
using Ns = std::int64_t;
constexpr Ns ms = 1000000, second = 1000 * ms;
constexpr u32 max_step = 10000;
struct CaptureConfig {
    std::string device, out, mode = "baseline";
    u32 width = 640, height = 480, fps = 30, buffers = 4, duration = 120;
    u32 timeout_ms = 2000, hold_ms = 0, skip_every = 0;
};
struct DeviceInfo {
    std::string driver, card, bus;
    u32 caps = 0;
    std::vector<std::string> formats;
    bool candidate = false;
};
struct ActiveFormat {
    u32 width = 0, height = 0, stride = 0, size = 0, buffers = 0, numerator = 0, denominator = 0;
    std::string fourcc = "unknown";
    int field = -1;
};
struct FrameRecord {
    Count number = 0;
    u32 sequence = 0, index = 0, bytes = 0, flags = 0;
    Ns device_us = 0, dq = 0, q_begin = -1, q_end = -1;
    const char *seq_state = "first", *action = "abort", *q_result = "not_attempted";
    int gap = -1;
};
// Literal names only. No pointers into a video buffer or a temporary error string.
struct EventRecord {
    Ns t = -1;
    Count frame = 0;
    const char *kind = "", *operation = "", *detail = "";
    int err = 0, value = -1;
};
struct SessionSummary {
    Ns start = -1, elapsed = 0;
    Count dq = 0, returned = 0, valid = 0, checked = 0, skipped = 0, sum = 0;
    Count errors = 0, invalid = 0, aborted = 0, missing = 0, repeats = 0, jumps = 0;
    Count timeouts = 0, frame_lost = 0, event_lost = 0;
    int status = 0;
    const char* reason = "duration";
    EventRecord first_failure{};
    bool failed = false;
};
struct Failure {
    const char* operation;
    int err;
    const char* detail = "";
};
} // namespace diag
