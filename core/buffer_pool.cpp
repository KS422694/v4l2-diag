#include "buffer_pool.h"
#include <cerrno>
#include <sys/mman.h>
namespace diag {
static constexpr auto capture = V4L2_BUF_TYPE_VIDEO_CAPTURE;
BufferPool::~BufferPool() {
    stop();
}
void BufferPool::start(u32 requested, ActiveFormat& a) {
    v4l2_requestbuffers req{};
    req.type = capture;
    req.memory = V4L2_MEMORY_MMAP;
    req.count = requested;
    dev.call(VIDIOC_REQBUFS, &req, "REQBUFS");
    allocated = req.count != 0;
    a.buffers = req.count;
    if (req.count < 2)
        throw Failure{"REQBUFS", 0, "requires at least two buffers"};
    slots.reserve(req.count);
    for (u32 i = 0; i < req.count; ++i) {
        v4l2_buffer b{};
        b.type = capture;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        dev.call(VIDIOC_QUERYBUF, &b, "QUERYBUF");
        if (b.index != i || !b.length)
            throw Failure{"QUERYBUF", 0, "invalid slot"};
        void* p = dev.os.map(dev.fd, b.length, b.m.offset);
        if (p == MAP_FAILED)
            throw Failure{"mmap", errno};
        slots.push_back({p, b.length, Owner::mapped});
    }
    for (u32 i = 0; i < req.count; ++i)
        enqueue(i);
    auto type = capture;
    dev.call(VIDIOC_STREAMON, &type, "STREAMON");
    streaming = true;
}
void BufferPool::enqueue(u32 i) {
    v4l2_buffer b{};
    b.type = capture;
    b.memory = V4L2_MEMORY_MMAP;
    b.index = i;
    dev.call(VIDIOC_QBUF, &b, "QBUF");
    slots[i].owner = Owner::driver;
}
const unsigned char* BufferPool::acquire(u32 i, u32 bytes) {
    if (i >= slots.size() || slots[i].owner != Owner::driver || bytes > slots[i].length)
        throw Failure{"validate_slot", 0, "index, ownership or bytesused invalid"};
    slots[i].owner = Owner::application;
    return static_cast<const unsigned char*>(slots[i].addr);
}
void BufferPool::give_back(u32 i) {
    if (i >= slots.size() || slots[i].owner != Owner::application)
        throw Failure{"QBUF", 0, "slot not held"};
    enqueue(i);
}
void BufferPool::stop(Diagnostics* log) {
    auto record = [&](const char* op, int err) {
        if (log)
            log->fail(4, {log->s.start < 0 ? -1 : dev.os.now() - log->s.start, 0, "cleanup", op, "",
                          err});
    };
    if (streaming) {
        auto type = capture;
        if (dev.os.control(dev.fd, VIDIOC_STREAMOFF, &type) < 0)
            record("STREAMOFF", errno);
        streaming = false;
    }
    for (const auto& slot : slots)
        if (dev.os.unmap(slot.addr, slot.length) < 0)
            record("munmap", errno);
    slots.clear();
    if (allocated) {
        v4l2_requestbuffers req{};
        req.type = capture;
        req.memory = V4L2_MEMORY_MMAP;
        if (dev.os.control(dev.fd, VIDIOC_REQBUFS, &req) < 0)
            record("REQBUFS(0)", errno);
        allocated = false;
    }
}
} // namespace diag
