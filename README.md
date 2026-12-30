# v4l2-diag

**Linux 视频采集与链路诊断工具** · C++17 · V4L2 · MMAP · 单平面 YUYV

一只配置为 30 fps 的摄像头偶尔停一下。应用是否长时间占着缓冲区？驱动有没有标出错误帧？有多少帧只是业务代码主动跳过了处理？用三种受控工况采集同一个视频节点，导出可以逐帧追查的时间线。

[两分钟演示](docs/demo.md) · [采集与清理路径](docs/design.md) · [实测数据与验收](docs/validation.md) · [上游参考](THIRD_PARTY.md)

### 复现实例

VMware Ubuntu 的 vivid 虚拟设备协商为 640×480、30 fps，4 块缓冲。基线与延迟组各运行 3 次，每次 120 秒。

| 工况 | 平均出队帧率 | 三轮成功归还 | 三轮观测缺号 |
|---|---:|---:|---:|
| 快速归还 | 30.00 fps | 10,800 | 0 |
| 每帧额外持有 50 ms | 19.82 fps | 7,137 | 3,652 |

另一次主动跳过实验中，360 个有效帧跳过了 36 次亮度检查，全部成功归还，序号仍连续。可在仓库根目录运行 `python3 tests/verify.py docs/results`，无需摄像头即可用附带的 11 组会话复核。

## 构建

需要 Linux、CMake ≥ 3.16、支持 C++17 和 std::filesystem 的编译器，以及 Linux UAPI 头文件。Ubuntu 可用 `build-essential cmake linux-libc-dev`。采集程序直接访问内核接口，无 Qt、OpenCV 或 libv4l 依赖。可选的实验脚本用 Bash、Python 3 标准库与 tar。

```bash
git clone https://github.com/KS422694/v4l2-diag.git
cd v4l2-diag
build="$HOME/build/v4l2-diag"
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$build" -j
(cd "$build" && ctest -L unit --output-on-failure)
tool="$build/v4l2_diag"
```

## 选择视频节点

在自有测试机上可以使用 Linux vivid 虚拟视频设备。如果模块已加载，直接查看节点。需要使用虚拟设备且内核支持该模块时，可用 `sudo modprobe vivid` 临时加载。卸载前先确保没有程序在用该模块。

```bash
grep -H . /sys/class/video4linux/video*/name
# 用上一步识别出的采集节点替换示例路径
dev=/dev/video0
"$tool" probe --device "$dev"
```

`probe` 只查询身份、能力和可枚举的单平面格式。`candidate=yes` 表示存在 YUYV 和流式采集能力，MMAP、实际分辨率、逐行场模式仍需在 `run` 中确认。选择有权限访问的设备，避免误开其他摄像头。测试只读取元数据和被检查帧的第一个亮度字节，不录制图像。

## 运行三种工况

```bash
"$tool" run --device "$dev" --duration 10
"$tool" run --device "$dev" --duration 10 --mode hold --hold-ms 50
"$tool" run --device "$dev" --duration 10 --mode skip --skip-every 10
```

| 参数 | 默认值 | 用法 |
|---|---|---|
| `--device` | 必填 | 两个子命令都要显式指定 |
| `--width --height --fps` | 640、480、30 | 请求值，驱动返回的结果见 session.txt |
| `--buffers` | 4 | 请求数至少 2，驱动分配不足 2 块时退出 |
| `--duration` | 120 | 开流后持续秒数，含首帧等待 |
| `--timeout-ms` | 2000 | 单次等帧期限，连续 3 次超时停止 |
| `--mode baseline` | 默认 | 读取首个亮度字节并快速归还 |
| `--mode hold --hold-ms N` | 需给出 N | 检查后额外持有 N 毫秒，停止时允许提前归还 |
| `--mode skip --skip-every N` | 需给出 N | 每第 N 个有效帧省略亮度检查，仍做序号分析和归还 |
| `--out` | `$HOME/v4l2-runs` | 每轮创建独占的 UTC 时间与 PID 子目录 |

## 读懂一次运行

终端打印 `session=...`。先读 `summary.md` 的实际帧率、缺号数、归还对账和时间分布。用 `events.csv` 的 frame_no 定位 `frames.csv` 中同号的行，再查 `session.txt` 核实本轮协商值。帧时间为相对开流的单调时钟纳秒，设备时间戳独立保留。主动跳过、序号缺口与驱动错误可能重叠，不能合成一个丢帧数。

事件表只索引首次缺号。统计全程缺号请查看帧表的 gap 列或摘要中的 gaps，不能用事件表行数代替。

| 退出码 | 含义 |
|---:|---|
| 0 | 探测满足候选条件，或有有效帧且按时完成采集和导出 |
| 2 | 参数错误，如缺少模式参数、非法数字或重复选项 |
| 3 | 节点不可用、能力不符或初始化失败 |
| 4 | 采集、归还或清理失败，连续超时，或到期无有效帧 |
| 5 | 输出目录、文件写入或明细容量问题，优先于其他状态 |
| 130 / 143 | SIGINT / SIGTERM 受控停止，保留已采集明细 |

### 常见问题

- **Permission denied**　检查 `ls -l "$dev"`、当前用户组和会话 ACL。给实际运行用户授予所需节点的权限即可，无需将整个程序以 root 身份运行。
- **没有 /dev/videoN**　检查内核是否提供 vivid，或 VMware 是否已将目标 USB 摄像头交给 Linux。虚拟设备无法验证真实 USB 带宽或硬件时钟。
- **格式被拒绝**　检查单平面 VIDEO_CAPTURE、STREAMING、YUYV、逐行模式。只支持 MJPEG、多平面或隔行输入的节点不在 v1.0 范围。
- **返回 5**　先检查 stderr 和目录可写性。每轮最多保留 65,536 条帧明细和 1,024 条事件。缩短采集时间可避免帧表耗尽。强制结束进程可能丢失内存中尚未导出的记录。

## 测试与复现

```bash
# 未设置 V4L2_TEST_DEVICE 时，设备测试标为跳过
(cd "$build" && V4L2_TEST_DEVICE="$dev" ctest -L device -V)
# 独占节点，运行约 13 分钟。使用未存在的输出目录和压缩包路径。
results="$HOME/v4l2-runs/bench-$(date +%s)"
mkdir -p "$HOME/v4l2-runs"
bash tests/measure.sh "$tool" "$dev" "$results" "$results.tar.gz"
python3 tests/verify.py "$results"
```

只测 Linux 视频节点到应用归还缓冲区的这一段。性能数据需同时说明内核、设备、实际参数与负载。MMAP 允许直接访问映射区，整条硬件链路的复制次数未测。用本项目不能证明传感器、USB、编码或显示端是否发生了故障。
