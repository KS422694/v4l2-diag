#include "diagnostics.h"
#include <algorithm>
namespace diag {
Distribution distribution(std::vector<Ns> v) {
    if (v.empty())
        return {};
    std::sort(v.begin(), v.end());
    auto rank = [&](size_t p) { return v[(p * v.size() + 99) / 100 - 1]; };
    return {v.size(), rank(50), rank(95), rank(99), v.back()};
}
Diagnostics::Diagnostics(size_t nf, size_t ne) : frame_limit(nf), event_limit(ne) {
    frames.reserve(nf);
    events.reserve(ne);
}
void Diagnostics::event(EventRecord e) {
    if (events.size() < event_limit)
        events.push_back(e);
    else
        ++s.event_lost;
}
void Diagnostics::fail(int code, EventRecord e) {
    event(e);
    if (!s.failed) {
        s.failed = true;
        s.first_failure = e;
        s.reason = e.operation;
        s.status = code;
    }
}
FrameRecord Diagnostics::dequeue(const v4l2_buffer& b, Ns at) {
    FrameRecord f;
    f.number = ++s.dq;
    f.dq = at;
    f.index = b.index;
    f.sequence = b.sequence;
    f.flags = b.flags;
    f.bytes = b.bytesused;
    f.device_us = Ns(b.timestamp.tv_sec) * 1000000 + b.timestamp.tv_usec;
    if (b.flags & V4L2_BUF_FLAG_ERROR)
        ++s.errors;
    if (f.number > 1) {
        u32 d = f.sequence - prev;
        if (!d) {
            f.seq_state = "repeat";
            ++s.repeats;
        } else if (d == 1) {
            f.seq_state = "continuous";
            f.gap = 0;
        } else if (d <= max_step) {
            f.seq_state = "gap";
            f.gap = int(d - 1);
            s.missing += d - 1;
        } else {
            f.seq_state = "jump";
            ++s.jumps;
        }
        // Every gap is already represented in frames.csv. Index the first one
        // in events.csv without exhausting the smaller event table under load.
        if (d == 0 || d > max_step || (d >= 2 && s.missing == d - 1))
            event({at, f.number, "sequence", "DQBUF", f.seq_state, 0, f.gap});
    }
    prev = b.sequence;
    return f;
}
void Diagnostics::save(const FrameRecord& f) {
    if (frames.size() < frame_limit)
        frames.push_back(f);
    else
        ++s.frame_lost;
}
} // namespace diag
