#include "video_device.h"
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <utility>

namespace diag {
int System::open_node(const char* path) {
    return ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
}
int System::control(int fd, unsigned long op, void* p) {
    return ::ioctl(fd, op, p);
}
void* System::map(int fd, u32 len, u32 off) {
    return ::mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, off);
}
int System::unmap(void* p, u32 len) {
    return ::munmap(p, len);
}
int System::close_node(int fd) {
    return ::close(fd);
}
int System::wait(pollfd* p, int timeout) {
    return ::poll(p, p ? 1 : 0, timeout);
}
Ns System::now() {
    timespec t{};
    ::clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * second + t.tv_nsec;
}
int VideoDevice::release() {
    if (fd < 0)
        return 0;
    return os.close_node(std::exchange(fd, -1));
}
VideoDevice::~VideoDevice() {
    release();
}
void VideoDevice::call(unsigned long op, void* p, const char* name) {
    if (os.control(fd, op, p) < 0)
        throw Failure{name, errno};
}
static std::string code(u32 v) {
    // V4L2 marks big-endian formats in bit 31, outside the four printable characters.
    const bool big_endian = (v & (1U << 31)) != 0;
    v &= ~(1U << 31);
    std::string s;
    for (unsigned i = 0; i < 4; i++) {
        const auto c = (v >> (8 * i)) & 255;
        s += (c >= 32 && c <= 126) ? char(c) : '?';
    }
    if (big_endian)
        s += "-BE";
    return s;
}
template <size_t N> static std::string label(const __u8 (&s)[N]) {
    auto p = reinterpret_cast<const char*>(s);
    return {p, strnlen(p, N)};
}
void VideoDevice::inspect(const std::string& path, DeviceInfo& info) {
    fd = os.open_node(path.c_str());
    if (fd < 0)
        throw Failure{"open", errno};
    v4l2_capability cap{};
    call(VIDIOC_QUERYCAP, &cap, "QUERYCAP");
    info.driver = label(cap.driver);
    info.card = label(cap.card);
    info.bus = label(cap.bus_info);
    info.caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
    if (!(info.caps & V4L2_CAP_VIDEO_CAPTURE))
        return;
    for (u32 i = 0;; ++i) {
        v4l2_fmtdesc f{};
        f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        f.index = i;
        if (os.control(fd, VIDIOC_ENUM_FMT, &f) < 0) {
            if (errno == EINVAL)
                break;
            throw Failure{"ENUM_FMT", errno};
        }
        info.formats.push_back(code(f.pixelformat) + " " + label(f.description));
        if (f.pixelformat == V4L2_PIX_FMT_YUYV && (info.caps & V4L2_CAP_STREAMING))
            info.candidate = true;
    }
}
void VideoDevice::negotiate(const CaptureConfig& c, ActiveFormat& a) {
    v4l2_format f{};
    f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    auto& p = f.fmt.pix;
    p.width = c.width;
    p.height = c.height;
    p.field = V4L2_FIELD_NONE;
    p.pixelformat = V4L2_PIX_FMT_YUYV;
    call(VIDIOC_S_FMT, &f, "S_FMT");
    a.width = p.width;
    a.height = p.height;
    a.stride = p.bytesperline;
    a.size = p.sizeimage;
    a.fourcc = code(p.pixelformat);
    a.field = p.field;
    if (p.pixelformat != V4L2_PIX_FMT_YUYV || p.field != V4L2_FIELD_NONE || !a.width || !a.height ||
        Count(a.width) * 2 > a.stride)
        throw Failure{"S_FMT", 0, "expected progressive YUYV with valid stride"};
    v4l2_streamparm sp{};
    sp.type = f.type;
    auto& v = sp.parm.capture;
    if (os.control(fd, VIDIOC_G_PARM, &sp) < 0) {
        if (errno == ENOTTY || errno == EINVAL)
            return;
        throw Failure{"G_PARM", errno};
    }
    if (v.capability & V4L2_CAP_TIMEPERFRAME) {
        v.timeperframe = {1, c.fps};
        if (os.control(fd, VIDIOC_S_PARM, &sp) < 0) {
            if (errno == ENOTTY || errno == EINVAL)
                return;
            throw Failure{"S_PARM", errno};
        }
    }
    if (v.timeperframe.numerator && v.timeperframe.denominator) {
        a.numerator = v.timeperframe.numerator;
        a.denominator = v.timeperframe.denominator;
    }
}
int probe(System& os, const std::string& path) {
    VideoDevice d(os);
    DeviceInfo info;
    try {
        d.inspect(path, info);
        std::cout << "device=" << path << " driver=" << info.driver << " card=" << info.card
                  << " bus=" << info.bus << " caps=0x" << std::hex << info.caps << std::dec << "\n";
        for (auto& f : info.formats)
            std::cout << "  " << f << "\n";
        std::cout << "single-plane streaming YUYV candidate=" << (info.candidate ? "yes" : "no")
                  << " (MMAP and field checked on run)\n";
        if (d.release() < 0)
            throw Failure{"close", errno};
        return info.candidate ? 0 : 3;
    } catch (const Failure& e) {
        std::cerr << path << " " << e.operation << " errno=" << e.err << " " << strerror(e.err)
                  << "\n";
        return 3;
    }
}
} // namespace diag
