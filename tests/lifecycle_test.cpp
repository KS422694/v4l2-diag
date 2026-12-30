#include "core/capture_session.h"
#include "check.h"
#include <sys/mman.h>
#include <cerrno>
#include <cstring>
using namespace diag;
struct Fake : System {
    std::string fault, trace;
    volatile sig_atomic_t sig = 0;
    Ns clock = 0;
    int mapped = 0, unmapped = 0, queues = 0, reads = 0, waits = 0;
    unsigned char data[4][4]{};
    explicit Fake(std::string f) : fault(std::move(f)) {}
    int error(int n = EIO) {
        errno = n;
        return -1;
    }
    int open_node(const char*) override {
        trace += "O";
        return 7;
    }
    int close_node(int fd) override {
        CHECK(fd == 7);
        trace += "C";
        return 0;
    }
    Ns now() override { return clock; }
    int wait(pollfd* p, int t) override {
        CHECK(t <= 100 && t > 0);
        ++waits;
        clock += t * ms;
        if (!p) {
            sig = SIGINT;
            return error(EINTR);
        }
        if (fault == "timeout" && waits % 2)
            return 0;
        if (fault == "interrupt" && waits == 1)
            return error(EINTR);
        p->revents = fault == "hup" ? POLLHUP | POLLIN : POLLIN;
        return 1;
    }
    void* map(int, u32 len, u32 off) override {
        CHECK(len == 4 && off == u32(mapped * 4));
        if (fault == "map" && mapped == 2) {
            errno = ENOMEM;
            return MAP_FAILED;
        }
        trace += "M";
        return data[mapped++];
    }
    int unmap(void* ptr, u32 len) override {
        CHECK(unmapped < mapped && ptr == data[unmapped] && len == 4);
        ++unmapped;
        trace += "U";
        return 0;
    }
    int control(int, unsigned long op, void* arg) override {
        switch (op) {
        case VIDIOC_QUERYCAP: {
            auto& c = *static_cast<v4l2_capability*>(arg);
            c.capabilities = V4L2_CAP_DEVICE_CAPS;
            c.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
            break;
        }
        case VIDIOC_ENUM_FMT: {
            auto& f = *static_cast<v4l2_fmtdesc*>(arg);
            if (f.index)
                return error(EINVAL);
            f.pixelformat = V4L2_PIX_FMT_YUYV;
            break;
        }
        case VIDIOC_S_FMT: {
            auto& p = static_cast<v4l2_format*>(arg)->fmt.pix;
            p.width = 2;
            p.height = 1;
            p.bytesperline = 4;
            if (fault == "field")
                p.field = V4L2_FIELD_INTERLACED;
            break;
        }
        case VIDIOC_G_PARM:
            return error(ENOTTY);
        case VIDIOC_REQBUFS: {
            auto& r = *static_cast<v4l2_requestbuffers*>(arg);
            if (r.count) {
                trace += "A";
                if (fault == "one")
                    r.count = 1;
            } else
                trace += "R";
            break;
        }
        case VIDIOC_QUERYBUF: {
            auto& b = *static_cast<v4l2_buffer*>(arg);
            b.length = 4;
            b.m.offset = 4 * b.index;
            break;
        }
        case VIDIOC_STREAMON:
            if (fault == "start")
                return error();
            trace += "S";
            break;
        case VIDIOC_STREAMOFF:
            trace += "T";
            if (fault == "q" || fault == "cleanup")
                return error(ENODEV);
            break;
        case VIDIOC_QBUF:
            if (++queues > 4 && fault == "q")
                return error();
            break;
        case VIDIOC_DQBUF: {
            ++reads;
            if (fault == "dq")
                return error();
            if (fault == "timeout")
                return error(EAGAIN);
            auto& b = *static_cast<v4l2_buffer*>(arg);
            b.index = fault == "index" ? 9 : 2;
            b.bytesused = fault == "invalid" ? 0 : (fault == "bytes" ? 5 : 4);
            b.sequence = reads;
            if (fault == "driver")
                b.flags = V4L2_BUF_FLAG_ERROR;
            break;
        }
        default:
            CHECK(false);
        }
        return 0;
    }
};
int main() {
    for (std::string fault :
         {"map", "start", "dq", "q", "cleanup", "index", "bytes", "timeout", "hold", "driver",
          "invalid", "interrupt", "hup", "field", "one", "limit", "ok"}) {
        Fake api(fault);
        CaptureConfig c;
        c.duration = 1;
        c.timeout_ms = 250;
        if (fault == "hold")
            c.hold_ms = 500;
        CaptureSession session(api, c, api.sig, fault == "limit" ? 1 : 32, 16);
        session.execute();
        const auto& d = session.log;
        const auto& s = d.s;
        std::cout << fault << " " << api.trace << " " << s.status << "\n";
        if (fault == "map") {
            CHECK(api.trace == "OAMMUURC" && s.status == 3);
            continue;
        }
        if (fault == "field") {
            CHECK(api.trace == "OC" && s.status == 3);
            continue;
        }
        if (fault == "one") {
            CHECK(api.trace == "OARC" && s.status == 3);
            continue;
        }
        if (fault == "start") {
            CHECK(api.trace == "OAMMMMUUUURC" && s.status == 3);
            continue;
        }
        CHECK(api.trace == "OAMMMMSTUUUURC");
        if (fault == "hold") {
            CHECK(s.status == 130 && s.returned == 1 && s.checked == 1);
            continue;
        }
        if (fault == "limit") {
            CHECK(s.status == 5 && s.frame_lost == s.dq - 1 && s.dq > 1);
            continue;
        }
        if (fault == "ok" || fault == "interrupt") {
            CHECK(s.status == 0 && s.returned == s.dq && s.dq > 1 && !s.timeouts);
            continue;
        }
        CHECK(s.status == 4);
        if (fault == "timeout")
            CHECK(s.timeouts == 3 && api.clock == 750 * ms && api.reads > 0);
        if (fault == "hup")
            CHECK(!api.reads && d.events[0].value == (POLLHUP | POLLIN));
        if (fault == "dq" || fault == "timeout" || fault == "hup")
            CHECK(!s.dq && api.queues == 4);
        if (fault == "index" || fault == "bytes")
            CHECK(s.aborted == 1 && api.queues == 4 && !s.returned);
        if (fault == "q")
            CHECK(s.first_failure.err == EIO && d.events[1].err == ENODEV && s.dq == 1 &&
                  !s.returned);
        if (fault == "driver" || fault == "invalid")
            CHECK(!s.valid && s.dq == s.returned && s.dq > 0);
    }
}
