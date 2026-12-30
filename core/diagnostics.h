#pragma once
#include "types.h"
namespace diag {
struct Distribution {
    Count n = 0;
    Ns median = 0, p95 = 0, p99 = 0, maximum = 0;
};
Distribution distribution(std::vector<Ns>);
struct Diagnostics {
    SessionSummary s;
    std::vector<FrameRecord> frames;
    std::vector<EventRecord> events;
    size_t frame_limit, event_limit;
    explicit Diagnostics(size_t nf = 65536, size_t ne = 1024);
    void event(EventRecord);
    void fail(int, EventRecord);
    FrameRecord dequeue(const v4l2_buffer&, Ns);
    void save(const FrameRecord&);
    bool incomplete() const { return s.frame_lost || s.event_lost; }

  private:
    u32 prev = 0;
};
} // namespace diag
