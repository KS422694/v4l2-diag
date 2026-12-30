#pragma once
#include "types.h"
#include <csignal>
#include <poll.h>

namespace diag {
struct System {
    virtual ~System() = default;
    virtual int open_node(const char*);
    virtual int control(int, unsigned long, void*);
    virtual void* map(int, u32, u32);
    virtual int unmap(void*, u32);
    virtual int close_node(int);
    virtual int wait(pollfd*, int);
    virtual Ns now();
};
struct VideoDevice {
    System& os;
    int fd = -1;
    explicit VideoDevice(System& api) : os(api) {}
    VideoDevice(const VideoDevice&) = delete;
    VideoDevice& operator=(const VideoDevice&) = delete;
    ~VideoDevice();
    int release();
    void inspect(const std::string&, DeviceInfo&);
    void negotiate(const CaptureConfig&, ActiveFormat&);
    void call(unsigned long, void*, const char*);
};
int probe(System&, const std::string&);
} // namespace diag
