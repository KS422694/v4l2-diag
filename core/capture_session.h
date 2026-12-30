#pragma once
#include "buffer_pool.h"
namespace diag {
class CaptureSession {
    System& os;
    const CaptureConfig& cfg;
    volatile sig_atomic_t& signal;
    void loop(VideoDevice&, BufferPool&);
    void process(BufferPool&, FrameRecord&, Ns);

  public:
    DeviceInfo info;
    ActiveFormat active;
    Diagnostics log;
    CaptureSession(System& api, const CaptureConfig& c, volatile sig_atomic_t& sig,
                   size_t nf = 65536, size_t ne = 1024)
        : os(api), cfg(c), signal(sig), log(nf, ne) {}
    void execute();
};
} // namespace diag
