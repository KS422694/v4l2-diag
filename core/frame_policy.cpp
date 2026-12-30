#include "frame_policy.h"
namespace diag {
bool apply_policy(const CaptureConfig& c, const ActiveFormat& a, FrameRecord& f,
                  const unsigned char* data, Diagnostics& d) {
    auto& s = d.s;
    // Width*2 <= stride. Height and stride have 32 bits, so the product fits.
    Count minimum = Count(a.height - 1) * a.stride + Count(a.width) * 2;
    if (f.flags & V4L2_BUF_FLAG_ERROR) {
        f.action = "error";
        d.event({f.dq, f.number, "driver_error", "DQBUF", "V4L2_BUF_FLAG_ERROR"});
    } else if (!f.bytes || f.bytes < minimum) {
        f.action = "invalid";
        ++s.invalid;
        d.event({f.dq, f.number, "invalid", "DQBUF", "empty or short payload"});
    } else {
        ++s.valid;
        if (c.skip_every && s.valid % c.skip_every == 0) {
            f.action = "skip";
            ++s.skipped;
        } else {
            f.action = c.hold_ms ? "hold" : "check";
            s.sum += data[0];
            ++s.checked;
            return c.hold_ms != 0;
        }
    }
    return false;
}
} // namespace diag
