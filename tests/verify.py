#!/usr/bin/env python3
"""Cross-check measure.sh output using only Python's standard library."""
import csv
import re
import sys
from pathlib import Path


def require(ok, message):
    if not ok:
        raise ValueError(message)


def rows(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def check_trial(trial, path):
    info = dict(x.split("=", 1) for x in
                (path / "session.txt").read_text(encoding="utf-8").splitlines())
    frames = rows(path / "frames.csv")
    events = rows(path / "events.csv")
    summary = (path / "summary.md").read_text(encoding="utf-8")
    expected = "SIGINT" if trial == "sigint" else "duration"
    require(events and events[-1]["event"] == "stop" and
            events[-1]["operation"] == expected, trial + " stop reason")
    require("明细 完整" in summary and frames, trial + " incomplete")
    width, height = int(info["width"]), int(info["height"])
    stride, count = int(info["bytesperline"]), int(info["buffers"])
    require(info["fourcc"] == "YUYV" and info["field"] == "1" and
            width > 0 and height > 0 and stride >= 2 * width, trial + " format")
    valid = skipped = missed = errors = invalid = jumps = repeats = 0
    last = prev = None
    n = int(info["skip_every"])
    times = {"interval": [], "hold": [], "q_ok": [], "q_failed": []}
    for i, f in enumerate(frames, 1):
        key = f"{trial}, frame {i}"
        require(i == int(f["frame_no"]) and 0 <= int(f["index"]) < count, key + " slot")
        dq, qb, qe = (int(f[k]) for k in ("dq_ns", "q_begin_ns", "q_end_ns"))
        require(0 <= dq <= qb <= qe <= int(info["elapsed_ns"]) and
                f["q_result"] == "ok", key + " ordering")
        if last is not None:
            require(dq >= last, key + " clock")
            times["interval"].append(dq - last)
        last = dq
        times["hold"].append(qb - dq)
        times["q_ok"].append(qe - qb)
        seq, state, gap = int(f["sequence"]), "first", ""
        if prev is not None:
            step = (seq - prev) % 2**32
            if step == 0:
                state = "repeat"
                repeats += 1
            elif step > 10000:
                state = "jump"
                jumps += 1
            else:
                gap = str(step - 1)
                state = "continuous" if step == 1 else "gap"
                missed += step - 1
        prev = seq
        require((state, gap) == (f["seq_state"], f["gap"]), key + " sequence")
        if int(f["flags"]) & 0x40:
            action = "error"
            errors += 1
        elif int(f["bytesused"]) < (height - 1) * stride + width * 2:
            action = "invalid"
            invalid += 1
        else:
            valid += 1
            action = "hold" if info["mode"] == "hold" else "check"
            if n and valid % n == 0:
                action = "skip"
                skipped += 1
        require(f["action"] == action, key + " policy")
    counters = dict(dq=len(frames), returned=len(frames), unreturned=0, valid=valid,
                    skipped=skipped, checked=valid-skipped, gaps=missed, errors=errors,
                    invalid=invalid, repeats=repeats, jumps=jumps, aborted=0,
                    timeouts=sum(e["event"] == "timeout" for e in events))
    for key, value in counters.items():
        require(re.search(rf"\b{key}={value}\b", summary), trial + " " + key)
    for key, samples in times.items():
        line = next(x for x in summary.splitlines() if x.startswith("| " + key + " |"))
        columns = [x.strip() for x in line.strip("|").split("|")]
        require(int(columns[1]) == len(samples), trial + " " + key)
        if samples:
            samples.sort()
            for p, actual in zip((50, 95, 99, 100), columns[2:]):
                rank = (len(samples) * p + 99) // 100
                require(int(round(float(actual) * 1e6)) == samples[rank-1],
                        trial + " " + key + " percentile")
    fps = len(frames)*1e9/int(info["elapsed_ns"])
    require(f"{fps:.6f} fps" in summary, trial + " fps")
    require(info["session_id"] == path.name, trial + " id")
    p99 = lambda k: times[k][(len(times[k])*99+99)//100-1]/1e6 if times[k] else 0
    return [trial, count, len(frames), valid, skipped, missed, f"{fps:.4f}",
            f"{p99('interval'):.6f}", f"{p99('hold'):.6f}"], info


def main(root):
    resources = {r["trial"]: r for r in rows(root / "resources.csv")}
    expected = {"buffers2", "buffers4", "buffers8", "skip10",
                "baseline1", "baseline2", "baseline3", "hold1", "hold2", "hold3"}
    require(set(resources) == expected, "missing/extra trial")
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(["trial", "buffers", "frames", "valid", "skipped", "gaps",
                     "fps", "interval_p99_ms", "hold_p99_ms", "cpu_percent", "rss_KiB"])
    reference = None
    for trial in ["sigint", *resources]:
        dirs = list((root / trial).glob("*/session.txt"))
        require(len(dirs) == 1, trial + " directory")
        result, info = check_trial(trial, dirs[0].parent)
        if trial == "sigint":
            continue
        r = resources[trial]
        cpu = 100 * float(r["cpu_s"]) / float(r["wall_s"])
        if trial.startswith(("baseline", "hold")):
            config = tuple(info[k] for k in ("device", "driver", "width", "height",
                                              "fourcc", "timeperframe", "buffers"))
            reference = reference or config
            require(config == reference and int(info["elapsed_ns"]) >= 120_000_000_000,
                    trial + " unequal conditions")
            is_hold = trial.startswith("hold")
            require(info["mode"] == ("hold" if is_hold else "baseline") and
                    int(info["hold_ms"]) == (50 if is_hold else 0), trial + " mode")
        elif trial == "skip10":
            require(info["skip_every"] == "10" and result[4] == result[3]//10, "skip10")
        else:
            require(info["requested_buffers"] == trial[-1], "buffer request")
        output.writerow([*result, f"{cpu:.4f}", r["peak_kib"]])


if __name__ == "__main__":
    main(Path(sys.argv[1]))
