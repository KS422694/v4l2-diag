#include "core/frame_policy.h"
#include "core/report_writer.h"
#include "check.h"
#include <cstring>
using namespace diag;
int main() {
    CaptureConfig c;
    c.skip_every = 2;
    ActiveFormat a;
    a.width = 2;
    a.height = 2;
    a.stride = 6;
    Diagnostics d;
    unsigned char y = 9;
    auto feed = [&](u32 seq, u32 len, u32 flags) {
        v4l2_buffer b{};
        b.sequence = seq;
        b.bytesused = len;
        b.flags = flags;
        auto f = d.dequeue(b, seq);
        apply_policy(c, a, f, len < 10 || flags ? nullptr : &y, d);
        d.save(f);
        return std::string(f.action);
    };
    CHECK(feed(100, 10, 0) == "check");
    CHECK(feed(101, 10, 0) == "skip");
    CHECK(feed(102, 10, 0) == "check");
    CHECK(feed(104, 10, V4L2_BUF_FLAG_ERROR) == "error");
    CHECK(d.s.dq == 4 && d.s.valid == 3 && d.s.checked == 2 && d.s.sum == 18);
    CHECK(d.s.errors == 1 && d.s.skipped == 1 && d.s.missing == 1);
    CHECK(feed(104, 0, 0) == "invalid");
    CHECK(feed(105, 9, 0) == "invalid");
    CHECK(feed(106, 10, 0) == "skip");
    feed(UINT32_MAX, 10, 0);
    feed(0, 10, 0);
    feed(10000, 10, 0);
    feed(20001, 10, 0);
    CHECK(d.s.repeats == 1 && d.s.missing == 10000 && d.s.jumps == 2 && d.s.invalid == 2);
    CHECK(std::strcmp(d.frames[8].seq_state, "continuous") == 0);
    Diagnostics slow;
    for (u32 i = 0; i < 2400; ++i) {
        v4l2_buffer b{};
        b.sequence = i + i / 2;
        slow.save(slow.dequeue(b, i));
    }
    CHECK(!slow.incomplete() && slow.s.missing == 1199 && slow.frames.size() == 2400);
    CHECK(slow.events.size() == 1 && slow.events[0].frame == 3 && slow.frames.back().gap == 0);
    CHECK(slow.frames[2398].gap == 1);
    CHECK(!distribution({}).n);
    auto q = distribution({4, 2, 3, 1});
    CHECK(q.median == 2 && q.p95 == 4 && q.p99 == 4 && q.maximum == 4);
    std::vector<Ns> samples;
    for (int i = 100; i > 0; --i)
        samples.push_back(i);
    q = distribution(samples);
    CHECK(q.median == 50 && q.p95 == 95 && q.p99 == 99);
    volatile sig_atomic_t sig = 0;
    System os;
    CaptureSession s(os, c, sig, 1, 1);
    for (int i = 0; i < 4; ++i) {
        s.log.save(s.log.dequeue({}, i));
    }
    CHECK(s.log.s.dq == 4 && s.log.s.frame_lost == 3 && s.log.s.event_lost == 2);
    auto dir = create_session(std::filesystem::temp_directory_path().string());
    CHECK(write_report(dir, c, s) == 5);
    std::filesystem::remove_all(dir);
    CaptureSession io(os, c, sig);
    auto bad = create_session(std::filesystem::temp_directory_path().string());
    std::filesystem::create_symlink("/dev/full", bad / "frames.csv");
    CHECK(write_report(bad, c, io) == 5);
    CHECK(std::filesystem::exists(bad / "summary.md"));
    std::filesystem::remove_all(bad);
}
