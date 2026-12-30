# 上游参考与复用说明

采集、指标、报告和测试代码按项目规格实现。没有在源码树中打包第三方库、驱动或视频文件。构建依赖由本机提供的 Linux 用户空间头文件、C++ 标准库与系统 C 库。发行二进制时请按目标系统实际工具链核对许可。

| 资料 | 用途 |
|---|---|
| [V4L2 用户空间 API](https://docs.kernel.org/userspace-api/media/v4l/v4l2.html) | 能力查询、格式协商、流式采集接口契约 |
| [MMAP](https://docs.kernel.org/userspace-api/media/v4l/mmap.html) · [QBUF 与 DQBUF](https://docs.kernel.org/userspace-api/media/v4l/vidioc-qbuf.html) · [缓冲字段](https://docs.kernel.org/userspace-api/media/v4l/buffer.html) | 队列所有权、时间戳与序号边界 |
| [Linux capture.c 示例](https://docs.kernel.org/userspace-api/media/v4l/capture.c.html) | 对照采集生命周期 |
| [v4l-utils 的流处理实现](https://github.com/gjasny/v4l-utils/blob/master/utils/v4l2-ctl/v4l2-ctl-streaming.cpp) | 参考设备工具怎样处理帧序号与流式采集，不链接、不调用该程序 |
| [vivid](https://docs.kernel.org/admin-guide/media/vivid.html) | 外部内核测试驱动，运行样本来自虚拟设备 |

上游源码许可由各自项目及文件声明决定。参考资料的许可不自动授予本仓库代码任何特定开源许可。
