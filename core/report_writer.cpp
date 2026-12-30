#include "report_writer.h"
#include <sys/utsname.h>
#include <unistd.h>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <cstring>
#include <cerrno>
#include <sstream>

namespace diag {
namespace fs = std::filesystem;
fs::path create_session(const std::string& root) {
    fs::create_directories(root);
    auto t = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&t, &utc);
    std::ostringstream name;
    name << std::put_time(&utc, "%Y%m%dT%H%M%SZ") << '-' << getpid();
    for (unsigned i = 0;; i++) {
        fs::path path = fs::path(root) / (name.str() + (i ? "-" + std::to_string(i) : ""));
        if (fs::create_directory(path))
            return path;
    }
}
static std::string show(Ns v) {
    return v < 0 ? "" : std::to_string(v);
}
static std::string csv(std::string s) {
    std::string value = "\"";
    for (char c : s) {
        if (c == '"')
            value += '"';
        value += c;
    }
    return value + '"';
}
static std::string detail(const EventRecord& e) {
    std::ostringstream text;
    text << e.detail;
    if (e.value >= 0)
        text << " " << e.value;
    if (e.err)
        text << " " << std::strerror(e.err);
    return text.str();
}
static void metrics(std::ostream& o, const char* key, std::vector<Ns> values) {
    auto d = distribution(std::move(values));
    o << "| " << key << " | " << d.n;
    if (!d.n)
        o << " | — | — | — | — |\n";
    else
        o << " | " << d.median / double(ms) << " | " << d.p95 / double(ms) << " | "
          << d.p99 / double(ms) << " | " << d.maximum / double(ms) << " |\n";
}
template <class Emit> static bool save(const fs::path& path, Emit emit) {
    try {
        std::ofstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(path);
        emit(out);
        out.close();
        return true;
    } catch (const std::exception& x) {
        const int err = errno;
        std::cerr << "write/close " << path << " " << x.what() << " errno=" << err << " "
                  << strerror(err) << '\n';
        return false;
    }
}
int write_report(const fs::path& dir, const CaptureConfig& c, const CaptureSession& session) {
    const auto& d = session.log;
    const auto& s = d.s;
    const auto& a = session.active;
    const auto& info = session.info;
    double fps = s.elapsed ? double(s.dq) * second / s.elapsed : 0;
    bool meta = save(dir / "session.txt", [&](auto& o) {
        utsname u{};
        uname(&u);
        o << "version=1.0\nsession_id=" << dir.filename().string() << "\nkernel=" << u.release
          << "\narch=" << u.machine << "\ndevice=" << c.device << "\ndriver=" << info.driver
          << "\ncard=" << info.card << "\nbus=" << info.bus << "\ncaps=" << info.caps
          << "\nmode=" << c.mode << "\nduration_s=" << c.duration << "\ntimeout_ms=" << c.timeout_ms
          << "\nhold_ms=" << c.hold_ms << "\nskip_every=" << c.skip_every
          << "\nrequested_width=" << c.width << "\nrequested_height=" << c.height
          << "\nrequested_fps=" << c.fps << "\nrequested_buffers=" << c.buffers
          << "\nwidth=" << a.width << "\nheight=" << a.height << "\nfourcc=" << a.fourcc
          << "\nfield=" << a.field << "\nbytesperline=" << a.stride << "\nsizeimage=" << a.size
          << "\nbuffers=" << a.buffers << "\ntimeperframe=";
        if (a.numerator)
            o << a.numerator << '/' << a.denominator;
        else
            o << "unknown";
        o << "\nframe_capacity=" << d.frame_limit << "\nevent_capacity=" << d.event_limit
          << "\nmax_step=" << max_step << "\nclock=CLOCK_MONOTONIC\nstart_ns=" << show(s.start)
          << "\nelapsed_ns=" << s.elapsed << '\n';
    });
    bool frames = save(dir / "frames.csv", [&](auto& o) {
        o << "frame_no,sequence,index,bytesused,flags,device_ts_us,dq_ns,q_begin_ns,q_end_ns,seq_"
             "state,gap,action,q_result\n";
        for (auto& f : d.frames)
            o << f.number << ',' << f.sequence << ',' << f.index << ',' << f.bytes << ',' << f.flags
              << ',' << f.device_us << ',' << f.dq << ',' << show(f.q_begin) << ',' << show(f.q_end)
              << ',' << f.seq_state << ',' << show(f.gap) << ',' << f.action << ',' << f.q_result
              << '\n';
    });
    bool events = save(dir / "events.csv", [&](auto& o) {
        o << "t_ns,frame_no,event,operation,errno,detail\n";
        for (auto& e : d.events)
            o << show(e.t) << ',' << (e.frame ? std::to_string(e.frame) : "") << ',' << csv(e.kind)
              << ',' << csv(e.operation) << ',' << (e.err ? std::to_string(e.err) : "") << ','
              << csv(detail(e)) << '\n';
    });
    bool complete = meta && frames && events && !d.incomplete();
    int status = complete ? s.status : 5;
    bool summary = save(dir / "summary.md", [&](auto& o) {
        o << std::fixed << std::setprecision(6) << "# V4L2 · " << c.mode << "\n\n"
          << "- 停止原因 " << s.reason << "，退出码 " << status << "，采集 "
          << s.elapsed / double(second) << " s\n"
          << "- 请求 " << c.width << "×" << c.height << " @ " << c.fps << " fps，缓冲 " << c.buffers
          << "；实际 " << a.width << "×" << a.height << " " << a.fourcc << "，缓冲 " << a.buffers
          << "，协商帧率 ";
        if (a.numerator)
            o << double(a.denominator) / a.numerator;
        else
            o << "未知";
        o << "，观测 " << fps << " fps\n"
          << "- dq=" << s.dq << " returned=" << s.returned << " unreturned=" << s.dq - s.returned
          << " valid=" << s.valid << " checked=" << s.checked << " skipped=" << s.skipped
          << " luma_sum=" << s.sum << "\n"
          << "- gaps=" << s.missing << " repeats=" << s.repeats << " jumps=" << s.jumps
          << " errors=" << s.errors << " invalid=" << s.invalid << " aborted=" << s.aborted
          << " timeouts=" << s.timeouts << "\n"
          << "- 明细 " << (complete ? "完整" : "不完整") << "，帧保留 " << d.frames.size()
          << " / 未保留 " << s.frame_lost << "，事件保留 " << d.events.size() << " / 未保留 "
          << s.event_lost << "\n"
          << "- 写出结果（1 成功） session.txt=" << meta << " frames.csv=" << frames
          << " events.csv=" << events << "\n"
          << "- CPU 与 RSS 未在进程内测量。对照实验另见外部采样。\n";
        if (s.failed)
            o << "- 首个错误 " << s.first_failure.operation << " errno=" << s.first_failure.err
              << " " << detail(s.first_failure) << "\n";
        o << "\n## 时间分布（ms，仅保留的帧）\n\n| 指标 | 样本数 | P50 | P95 | P99 | 最大 |\n"
             "|---|---:|---:|---:|---:|---:|\n";
        std::vector<Ns> intervals, held, ok, failed;
        Ns last = -1;
        for (auto& f : d.frames) {
            if (last >= 0)
                intervals.push_back(f.dq - last);
            last = f.dq;
            if (f.q_begin < 0)
                continue;
            held.push_back(f.q_begin - f.dq);
            (std::strcmp(f.q_result, "ok") == 0 ? ok : failed).push_back(f.q_end - f.q_begin);
        }
        metrics(o, "interval", std::move(intervals));
        metrics(o, "hold", std::move(held));
        metrics(o, "q_ok", std::move(ok));
        metrics(o, "q_failed", std::move(failed));
        o << "\n## 排查\n\n序号缺口、驱动标错与业务跳过分别统计。请比较同条件基线与持有时间，"
             "按 frame_no 查 frames.csv 和 "
             "events.csv。设备时间戳保持原值，不能据此定位物理链路故障。\n";
        int shown = 0;
        for (auto& e : d.events) {
            if (!e.frame || shown == 8)
                continue;
            o << "\n- 帧 " << e.frame << " " << e.kind << " " << e.operation << " " << detail(e)
              << "\n";
            ++shown;
        }
    });
    if (!summary)
        status = 5;
    if (s.failed)
        std::cerr << s.first_failure.operation << " errno=" << s.first_failure.err << " "
                  << detail(s.first_failure) << "\n";
    if (d.incomplete())
        std::cerr << "capacity exceeded: frames=" << s.frame_lost << " events=" << s.event_lost
                  << "\n";
    std::cout << "session=" << dir.string() << "\nstop=" << s.reason << " status=" << status
              << " fps=" << fps << " dq=" << s.dq << " returned=" << s.returned
              << " valid=" << s.valid << " gaps=" << s.missing << " errors=" << s.errors
              << " skipped=" << s.skipped << '\n';
    return status;
}
} // namespace diag
