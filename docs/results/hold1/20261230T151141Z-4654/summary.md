# V4L2 · hold

- 停止原因 duration，退出码 0，采集 120.001420 s
- 请求 640×480 @ 30 fps，缓冲 4；实际 640×480 YUYV，缓冲 4，协商帧率 30.000000，观测 19.824765 fps
- dq=2379 returned=2379 unreturned=0 valid=2379 checked=2379 skipped=0 luma_sum=425841
- gaps=1218 repeats=0 jumps=0 errors=0 invalid=0 aborted=0 timeouts=0
- 明细 完整，帧保留 2379 / 未保留 0，事件保留 2 / 未保留 0
- 写出结果（1 成功） session.txt=1 frames.csv=1 events.csv=1
- CPU 与 RSS 未在进程内测量。对照实验另见外部采样。

## 时间分布（ms，仅保留的帧）

| 指标 | 样本数 | P50 | P95 | P99 | 最大 |
|---|---:|---:|---:|---:|---:|
| interval | 2378 | 50.462972 | 50.795790 | 51.017848 | 51.516871 |
| hold | 2379 | 50.434338 | 50.762626 | 50.963785 | 51.471431 |
| q_ok | 2379 | 0.013674 | 0.029103 | 0.044089 | 0.514945 |
| q_failed | 0 | — | — | — | — |

## 排查

序号缺口、驱动标错与业务跳过分别统计。请比较同条件基线与持有时间，按 frame_no 查 frames.csv 和 events.csv。设备时间戳保持原值，不能据此定位物理链路故障。

- 帧 10 sequence DQBUF gap 1
