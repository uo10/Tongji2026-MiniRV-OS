# MiniRV-OS 架构概览

MiniRV-OS 是从零实现的简化 RISC-V 教学操作系统。项目参考 xv6 的模块划分和设计思想，但不导入、不复制 xv6 的完整源码。

## 分层

- `boot/`：A 负责的启动入口和启动阶段约定。
- `kernel/core/`：A 负责的内核核心，包括架构、内存、虚拟内存、同步、中断、Trap、系统调用核心、进程、调度和内核日志。
- `kernel/io/`：B 负责的设备、控制台、块缓存、文件系统、进程 I/O 上下文和文件类系统调用。
- `kernel/include/base/`：A/B 共享的基础类型、错误码和常量。
- `kernel/include/api/core/`：A 实现、B 可以调用的核心接口。
- `kernel/include/api/io/`：B 实现、A 可以调用的输入输出接口。
- `user/include/`：内核和用户程序共享的 ABI。
- `mkfs/`：B 实现的文件系统镜像制作工具。
- `tests/contracts/`：公共头文件编译契约检查。

## 设计边界

- A 的核心模块不能直接包含 B 私有头文件。
- B 的 I/O 模块不能直接包含 A 私有头文件。
- 双方共享能力必须通过 `kernel/include/base`、`kernel/include/api` 和 `user/include` 表达。
- 跨模块资源必须在接口文档中说明所有权、睡眠行为、I/O 行为和持锁调用规则。

## 当前阶段

当前进入 A/B 运行时集成阶段。A 核心 ELF 与 B 生产对象使用相同的 RISC-V
ISA、ABI 和 freestanding 规则构建，`check-integration` 验证跨模块符号闭包、
接口所有权和私有 include 边界。

测试替身只保留在 B 的独立 Host/QEMU 测试中，不进入生产组件构建。当前生产链路已
完成 `Kernel -> PID 1 -> exec("/init") -> fork -> exec("/sh") -> Shell`，并通过真实
VirtIO `fs.img` 提供目录、文件、管道与重定向。B 的固定容量物理块级 redo journal
在挂载早期完成崩溃恢复；当前 Web 分支在该生产系统之上叠加下述独立展示层。

## Web 可视化层

Web 可视化是生产系统之外的只读展示层，依赖方向固定为：

```text
Browser（Vue 3 + xterm.js）
    ↕ WebSocket
Host Bridge（Node.js + TypeScript）
    ↕ child_process stdin/stdout
QEMU（现有生产启动参数）
    ↕ UART
MiniRV-OS（/init → /sh → fork/exec → syscall → FS）
```

- `boot/observability.c` 在已有初始化完成点和真实 syscall/process/memory 路径旁产生
  只读事件；事件不参与初始化、调度、trap、系统调用返回值或文件系统决策。
- `demo-server/` 只负责 QEMU 生命周期、UART 字节转发、事件校验与当前状态投影。
  普通 UART 文本原样进入 Terminal；合法的 `@@EVENT` 帧按类型分发。
- `demo-server/src/fs/FsImageReader.ts` 根据仓库当前 `fs_format.h` 只读解析 QEMU 使用
  的同一个 `fs.img`。它不写 inode/bitmap，不清理或重放 journal，并在镜像状态不稳
  定时拒绝给出快照。
- `web/` 的六个区域只消费统一 WebSocket dispatcher 的真实消息。首次连接、重连和
  页面刷新都会重新请求 Host/QEMU 当前状态及最新磁盘快照；Terminal 历史不会伪造
  或重放。

Web 页面不是操作系统模拟器。所有终端、进程、内存、系统调用和文件系统信息均来自
真实运行的 MiniRV-OS/QEMU 或其真实 `fs.img`。Web 故障不会反向改变 Shell 命令
执行、`fork/exec/wait`、调度、syscall 或文件系统语义。
