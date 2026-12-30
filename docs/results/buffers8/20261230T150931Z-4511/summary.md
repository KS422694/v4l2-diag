# V4L2 · baseline

- 停止原因 duration，退出码 0，采集 10.001434 s
- 请求 640×480 @ 30 fps，缓冲 8；实际 640×480 YUYV，缓冲 8，协商帧率 30.000000，观测 29.995699 fps
- dq=300 returned=300 unreturned=0 valid=300 checked=300 skipped=0 luma_sum=53700
- gaps=0 repeats=0 jumps=0 errors=0 invalid=0 aborted=0 timeouts=0
- 明细 完整，帧保留 300 / 未保留 0，事件保留 1 / 未保留 0
- 写出结果（1 成功） session.txt=1 frames.csv=1 events.csv=1
- CPU 与 RSS 未在进程内测量。对照实验另见外部采样。

## 时间分布（ms，仅保留的帧）

| 指标 | 样本数 | P50 | P95 | P99 | 最大 |
|---|---:|---:|---:|---:|---:|
| interval | 299 | 33.268630 | 34.418009 | 35.067352 | 35.245670 |
| hold | 300 | 0.001979 | 0.004121 | 0.004737 | 0.005663 |
| q_ok | 300 | 0.003693 | 0.009312 | 0.013997 | 0.031357 |
| q_failed | 0 | — | — | — | — |

## 排查

序号缺口、驱动标错与业务跳过分别统计。请比较同条件基线与持有时间，按 frame_no 查 frames.csv 和 events.csv。设备时间戳保持原值，不能据此定位物理链路故障。
