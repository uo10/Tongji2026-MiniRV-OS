# MiniRV-OS Web 虚拟终端

## 数据链路

```text
Browser xterm.js
  ↕ terminal.input / terminal.output（WebSocket JSON）
Node.js Host Bridge
  ↕ child_process stdin / stdout
QEMU -nographic
  ↕ 16550A UART MMIO
MiniRV-OS Console
  ↕ fd 0/1/2 syscall
/sh → fork/exec/wait → 文件系统
```

Host Bridge 不解析命令，也不构造操作系统状态。浏览器输入作为不透明字符串写入
QEMU stdin；QEMU stdout/stderr 作为不透明输出发送到浏览器。文件系统变化只能由
MiniRV-OS 内的真实命令通过 syscall 和 VirtIO 块设备完成。

合法的 UART observability 帧由 Host Bridge 从普通 Terminal 输出中分离，分别发送
给 SystemStatus 和 BootTimeline。事件格式、真实性来源和防伪帧见
[`web-observability.md`](web-observability.md)。

## 启动

先构建真实生产制品并安装两个独立 Node 项目的依赖：

```sh
make kernel fs-image
(cd demo-server && npm install)
(cd web && npm install)
```

分别启动 Host Bridge 和 Vite：

```sh
(cd demo-server && npm run dev)
(cd web && npm run dev)
```

浏览器打开 `http://127.0.0.1:5173`，点击 **Start**。Host Bridge 默认只监听
`127.0.0.1:8080`，健康检查为 `/health`，WebSocket 为 `/ws`。

## WebSocket 协议

浏览器发送：

- `qemu.start`、`qemu.stop`、`qemu.restart`：生命周期操作。
- `terminal.input`：xterm.js 产生的原始输入，不包含命令级语义。

服务端发送：

- `qemu.status`：`stopped/starting/running/stopping/exited` 和退出信息。
- `terminal.output`：QEMU `stdout/stderr` 原始文本。
- `boot.stage`：内核或生产 `/sh` 已真实到达的启动阶段。
- `system.status`：真实 CPU、tick、进程表和物理页统计。
- `error`：Host Bridge 请求或 QEMU 进程错误。

## 验证

```sh
(cd demo-server && npm test)
make kernel fs-image
(cd demo-server && npm run test:integration)
(cd web && npm run build)
make test-system-integration CPUS=1
```

真实 QEMU 集成测试通过 WebSocket 逐条输入验收命令，等待真实 Shell 提示符和输出，
并验证全部启动阶段、持续增长的 tick 和页数守恒；不调用 Shell parser，也不读取
镜像来合成结果。
