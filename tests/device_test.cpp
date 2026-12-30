#include "core/capture_session.h"
#include "check.h"
#include <filesystem>
#include <fstream>
using namespace diag;
static size_t fd_count() {
    size_t n = 0;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
        (void)entry;
        ++n;
    }
    return n;
}
static size_t mappings(const std::string& dev) {
    std::ifstream input("/proc/self/maps");
    CHECK(input);
    size_t n = 0;
    for (std::string line; std::getline(input, line);)
        if (line.find(dev) != std::string::npos)
            ++n;
    return n;
}
int main() {
    auto path = std::getenv("V4L2_TEST_DEVICE");
    if (!path || !*path)
        return 77;
    CaptureConfig c;
    c.device = path;
    c.duration = 1;
    System os;
    volatile sig_atomic_t sig = 0;
    auto dev = std::filesystem::canonical(path).string();
    auto fds = fd_count(), maps = mappings(dev);
    for (int i = 0; i < 20; ++i) {
        CaptureSession session(os, c, sig);
        session.execute();
        const auto& s = session.log.s;
        std::cout << i + 1 << " stop=" << s.reason << " dq=" << s.dq << " valid=" << s.valid
                  << " returned=" << s.returned << " fds=" << fd_count()
                  << " maps=" << mappings(dev) << "\n";
        CHECK(s.status == 0 && s.dq == s.returned && s.valid > 0);
        CHECK(session.log.frames.front().number == 1 && session.log.frames.front().gap == -1);
        CHECK(fd_count() == fds && mappings(dev) == maps);
    }
}
