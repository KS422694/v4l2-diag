#pragma once
#include "video_device.h"
#include "diagnostics.h"
namespace diag {
class BufferPool {
    enum class Owner { mapped, driver, application };
    struct Slot {
        void* addr;
        u32 length;
        Owner owner;
    };
    VideoDevice& dev;
    std::vector<Slot> slots;
    bool allocated = false, streaming = false;
    void enqueue(u32);

  public:
    explicit BufferPool(VideoDevice& d) : dev(d) {}
    BufferPool(const BufferPool&) = delete;
    BufferPool& operator=(const BufferPool&) = delete;
    ~BufferPool();
    void start(u32, ActiveFormat&);
    const unsigned char* acquire(u32, u32);
    void give_back(u32);
    void stop(Diagnostics* log = nullptr);
};
} // namespace diag
