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

测试替身只保留在 B 的独立 Host/QEMU 测试中，不进入生产组件构建。完整用户态
启动仍等待 A 的 `fork`、ELF `exec`、首进程与启动编排；文件系统日志、崩溃恢复
和可视化前端继续延期。
