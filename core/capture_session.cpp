#include "capture_session.h"
#include "frame_policy.h"
#include <algorithm>
#include <cerrno>
#include <limits>

namespace diag {
static Ns deadline(Ns start, Ns span) {
    return start + std::min(span, std::numeric_limits<Ns>::max() - start);
}
static int slice(Ns remaining) {
    return int((std::min(remaining, 100 * ms) + ms - 1) / ms);
}
void CaptureSession::process(BufferPool& pool, FrameRecord& frame, Ns end) {
    auto& s = log.s;
    const unsigned char* data = nullptr;
    try {
        data = pool.acquire(frame.index, frame.bytes);
    } catch (const Failure& e) {
        ++s.aborted;
        log.save(frame);
        log.fail(4, {frame.dq, frame.number, "abort", e.operation, e.detail, e.err});
        return;
    }
    if (apply_policy(cfg, active, frame, data, log)) {
        Ns until = std::min(end, deadline(os.now(), cfg.hold_ms * ms));
        while (!signal) {
            Ns now = os.now();
            if (now >= until)
                break;
            if (os.wait(nullptr, slice(until - now)) < 0 && errno != EINTR) {
                log.fail(4, {now - s.start, frame.number, "failure", "hold_wait", "", errno});
                break;
            }
        }
    }
    // Never bypass the return of a legal slot, even on cancellation.
    frame.q_begin = os.now() - s.start;
    try {
        pool.give_back(frame.index);
        frame.q_end = os.now() - s.start;
        frame.q_result = "ok";
        ++s.returned;
    } catch (const Failure& e) {
        frame.q_end = os.now() - s.start;
        frame.q_result = "failed";
        log.fail(4, {frame.q_end, frame.number, "failure", e.operation, e.detail, e.err});
    }
    log.save(frame);
}
void CaptureSession::loop(VideoDevice& dev, BufferPool& pool) {
    auto& s = log.s;
    const auto end = deadline(s.start, cfg.duration * second);
    const Ns wait_budget = cfg.timeout_ms * ms;
    Ns next = deadline(s.start, wait_budget);
    int consecutive = 0;
    while (!signal && !s.failed) {
        Ns now = os.now();
        if (now >= end)
            break;
        if (now >= next) {
            ++s.timeouts;
            log.event({now - s.start, 0, "timeout", "poll", "frame deadline", 0, ++consecutive});
            if (consecutive == 3)
                throw Failure{"timeouts", ETIMEDOUT, "three consecutive timeouts"};
            next = deadline(now, wait_budget);
            continue;
        }
        pollfd p{dev.fd, POLLIN, 0};
        int rc = os.wait(&p, slice(std::min(end, next) - now));
        if (rc < 0) {
            if (errno == EINTR)
                continue;
            throw Failure{"poll", errno};
        }
        if (!rc)
            continue;
        if (p.revents & (POLLHUP | POLLNVAL | POLLERR)) {
            log.fail(4, {os.now() - s.start, 0, "poll_error", "poll", "revents", 0, p.revents});
            break;
        }
        if (!(p.revents & POLLIN) || signal || os.now() >= end)
            continue;
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        if (os.control(dev.fd, VIDIOC_DQBUF, &b) < 0) {
            if (errno == EAGAIN || errno == EINTR)
                continue;
            throw Failure{"DQBUF", errno};
        }
        auto frame = log.dequeue(b, os.now() - s.start);
        consecutive = 0;
        process(pool, frame, end);
        if (!s.failed)
            next = deadline(s.start + frame.q_end, wait_budget);
    }
}
void CaptureSession::execute() {
    VideoDevice dev(os);
    BufferPool pool(dev);
    auto& s = log.s;
    auto relative = [&]() -> Ns { return s.start < 0 ? -1 : os.now() - s.start; };
    try {
        dev.inspect(cfg.device, info);
        if (!info.candidate)
            throw Failure{"capabilities", 0, "requires single-plane streaming YUYV"};
        dev.negotiate(cfg, active);
        pool.start(cfg.buffers, active);
        s.start = os.now();
        loop(dev, pool);
    } catch (const Failure& e) {
        if (!(signal && e.err == EINTR))
            log.fail(s.start < 0 ? 3 : 4, {relative(), 0, "failure", e.operation, e.detail, e.err});
    } catch (const std::bad_alloc&) {
        log.fail(3, {relative(), 0, "failure", "allocation", "out of memory", ENOMEM});
    }
    s.elapsed = s.start < 0 ? 0 : relative();
    if (!s.failed) {
        if (signal) {
            s.status = 128 + signal;
            s.reason = signal == SIGINT ? "SIGINT" : "SIGTERM";
        } else if (!s.valid)
            log.fail(4, {s.elapsed, 0, "failure", "no_valid_frame"});
    }
    pool.stop(&log);
    if (dev.release() < 0)
        log.fail(4, {relative(), 0, "cleanup", "close", "", errno});
    if (log.incomplete())
        log.event({relative(), 0, "capacity", "records", "details truncated"});
    log.event({relative(), 0, "stop", s.reason});
    if (log.incomplete())
        s.status = 5;
}
} // namespace diag
