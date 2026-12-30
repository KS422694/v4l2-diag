# 从视频节点到会话报告

## 一条采集路径

```mermaid
flowchart LR
    C[命令行校验] --> D[VideoDevice]
    D --> B[BufferPool]
    B --> L[CaptureSession]
    L --> P[FramePolicy]
    P --> L
    L --> T[Diagnostics]
    L --> S[停流与释放]
    T --> R[ReportWriter]
    S --> R
```

从 [main](../app/main.cpp) 开始。`probe` 调用 [VideoDevice::inspect](../core/video_device.cpp)，优先看节点级 device_caps。只查询和枚举，不设置格式、不开流。`run` 先创建专用目录和预分配记录表，再由 [CaptureSession::execute](../core/capture_session.cpp) 打开设备，协商、建立映射和启动队列。一个进程执行一次会话，设备由一个线程独占。

### 谁拥有哪块内存

| 对象 | 保存什么 | 有效期 |
|---|---|---|
| CaptureConfig | 请求值，进入采集后只读 | 整次命令 |
| DeviceInfo / ActiveFormat | 设备报告的能力、格式、周期、实际分配数 | 探测或协商后至导出完成 |
| VideoDevice | 非阻塞 fd，禁止复制 | open 至 close |
| BufferPool::Slot | 映射地址、长度、mapped / driver / application 状态 | 单次成功映射至其释放 |
| FrameRecord / EventRecord | 元数据和固定的操作、分类名称 | 预分配表至报告写完，无图像地址 |
| SessionSummary | 全程计数、时长、停止原因和首次失败 | 同一会话，不跨轮复用 |

[BufferPool](../core/buffer_pool.cpp) 用请求返回的实际数量逐块 QUERYBUF 和 mmap。初始 QBUF 全部成功后再 STREAMON。映射一直存在，允许访问的时间窗口随缓冲所有权变化。初始入队不计入成功归还次数。

### 跟一帧走

1. `loop` 同时考虑会话期限、下一帧期限与 100 ms 停止检查间隔，按最短剩余时间 poll。EINTR 或 DQBUF 返回 EAGAIN 时保持原来的等帧期限，下一轮先检查停止条件。一次短等待结束不等于帧超时。
2. DQBUF 成功后读取单调时钟，`Diagnostics::dequeue` 复制 metadata。frame_no 是从 1 开始的本地编号，sequence 是设备序号，index 是缓冲槽号。驱动标错、空帧和主动跳过都参与序号比较。
3. `process` 用 index 检查槽归属和 bytesused 上界。结构损坏时停止队列，记录 abort 与 not_attempted，不向驱动提交猜出来的索引。
4. [apply_policy](../core/frame_policy.cpp) 先看 ERROR，再检查最少有效字节数 `(height−1)×bytesperline + width×2`。宽高非零，行跨度不小于 width×2，乘加用 64 位。首版不要求最后一行尾部填充也包含在 bytesused 中。
5. 对有效帧递增独立的有效序号，按该序号决定是否跳过。其余帧只读取一个亮度字节做无符号累计。hold 的额外等待可被停止、信号或会话到期缩短。首次检查、延迟等待和返回缓冲都在同一线程。
6. `q_begin_ns`、`q_end_ns` 包围归还操作，包括薄封装的开销。QBUF 成功后只处理值拷贝。最后一帧即使刚好收到停止请求也走正常归还路径。

### 跟一次失败走

当第三块映射失败，前两块已登记，STREAMON 尚未执行。`execute` 捕获带原始 errno 的 Failure，释放这两块映射，REQBUFS(0)，关闭 fd，仍尝试生成报告。可在 [lifecycle_test.cpp](../tests/lifecycle_test.cpp) 的 map 工况核对顺序。

运行中 DQBUF 的 EIO 没有可用索引，成功 DQBUF 并带 ERROR 标志仍有合法槽并需要归还。QBUF 失败保留本帧和失败时间，结束后 STREAMOFF 统一回收。后续清理失败单独记录，保留第一次失败。显式清理更新资源状态，析构不再重复操作。进程异常被强制终止时没有导出保证。

### 能从数字得出什么

- 实际帧率以从成功开流到采集循环结束的单调时间为分母。初始化、清理与写盘不计入。未知帧周期保持 unknown。
- interval 衡量两次成功出队的间隔。hold 衡量从出队至开始归还的应用占用时间。q_ok 与 q_failed 分开衡量发起归还到返回的时长。分位数在停流后排序，取第 ceil(p×n) 项。没有样本时表格保留空缺标记。
- [序号分析](../core/diagnostics.cpp) 按 32 位无符号差值比较。0 重复，1 连续，2～10,000 记差值减一的缺号，更大的步长仅标记跳变。每次都以本次值建立下一个比较基线。首帧以前、最后一帧以后的缺失没有推断依据。
- 帧表为每次出队保存 seq_state 和 gap。事件表为首次缺号建立索引，后续缺号只查帧表，以免持续延迟时重复记录耗尽事件容量。重复、异常跳变、驱动标错、载荷异常与系统错误仍单独记事件。事件表也受 1,024 条限制，超出时仍返回 5。
- flags 与设备原始微秒时间独立保留，不与应用时间直接相减。缺号只能说明观察序列不连续，单次卡顿的物理原因需要额外证据。
- [报告导出](../core/report_writer.cpp) 在设备关闭之后进行。明细表满后只增加缺失计数，不覆盖已保留的行。帧表不完整时，分位数只描述已保留前缀。汇总计数仍覆盖完整采集时段。输出依次尝试 session、frames、events、summary，每份都检查关闭结果。

### 实现取舍

测量对象是轻量工作负载下的采集路径。首版保留单线程、固定记录容量与停流后写盘。System 把设备调用、等待和时钟集中到一个小接口中，正常路径调用系统 API，测试才替换返回值。设备测试用进程 fd 与目标节点映射数比较每轮资源状态，不等同于完整内存泄漏分析。首版没有整帧复制、编码、GUI、网络传输、自动重开、板端移植或内核驱动实现。
