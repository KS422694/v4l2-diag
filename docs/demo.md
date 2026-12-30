# 两分钟演示

从仓库根目录按 [README](../README.md) 完成构建。先确认测试节点。下面以视频采集节点 /dev/video0 为例，其他节点请替换。

```bash
tool="$HOME/build/v4l2-diag/v4l2_diag"
dev=/dev/video0
"$tool" probe --device "$dev"
out=$(mktemp -d)
"$tool" run --device "$dev" --duration 10 --out "$out/base"
"$tool" run --device "$dev" --duration 10 --mode hold --hold-ms 50 --out "$out/slow"
"$tool" run --device "$dev" --duration 10 --mode skip --skip-every 10 --out "$out/skip"
```

## 先看结论，再定位帧

```bash
cat "$out/base"/*/session.txt
cat "$out/base"/*/summary.md
cat "$out/slow"/*/summary.md
head "$out/slow"/*/events.csv
awk -F, 'NR==1 || $10=="gap"' "$out/slow"/*/frames.csv | head
awk -F, 'NR==1 || $12=="skip"' "$out/skip"/*/frames.csv | head
```

1. 确认请求与协商的帧周期、宽高和分配数。若两次运行实际格式不同，不能只依据 fps 判断性能。
2. 比较 hold 与 interval 的 P99。30 fps 的名义周期约 33.33 ms。每帧额外占用 50 ms 时，单线程下一次出队会随之推迟。即使没有缺号，也可能出现帧率下降。
3. 从 events.csv 找到关联 frame_no。用下面命令查看对应帧和前后两帧。也可直接从上一步的 gap 行选出一个 frame_no。若无 gap，请如实记录。
4. 检查 skip 组每第十个有效帧的 action 和 q_result。skip 仍应归还。只有错误或载荷不足等情况才会让有效帧编号与 frame_no 的关系发生变化。

```bash
n=10  # 替换为要核对的 frame_no
awk -F, -v n="$n" 'NR==1 || ($1>=n-2 && $1<=n+2)' "$out/slow"/*/frames.csv
```

## 受控停止

前台运行下面的命令，等第一帧到达后按 Ctrl+C。退出后查看返回码和摘要。再做一次短采集，确认设备可重开。

```bash
"$tool" run --device "$dev" --duration 60 --mode hold --hold-ms 500 --out "$out/stop"
echo "$?"
cat "$out/stop"/*/summary.md
"$tool" run --device "$dev" --duration 2 --out "$out/reopen"
```

正常手动中断应为 130，成功出队数与成功归还数应相同。返回 5 时先检查写入或容量，再读会话里的原始停止原因。
