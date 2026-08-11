# MiniRV-OS

MiniRV-OS 是一个从零实现的简化 RISC-V 教学操作系统项目。

本项目参考 xv6 的模块划分和设计思想，但不导入、不复制 xv6 的完整源码。

当前仓库已经具备 A 的 RISC-V 启动、内存、Sv39、同步、中断、Trap、系统调用
核心、进程和调度基础，以及 B 的 UART、Console、VirtIO、文件系统、进程 I/O、
文件类系统调用、用户运行时、Shell 和文件系统镜像工具。

当前分支阶段负责把双方独立开发历史合并为可共同构建和验证的运行时基线。
完整用户态启动仍需继续实现 `fork`、ELF `exec`、首进程和正式启动编排。

## 常用检查

```text
make check-contracts
make kernel
make check-integration
make test-core
make test-b
make test
```

`make kernel` 构建 A 核心 ELF 和 B 生产对象；`make check-integration` 进一步检查
跨模块符号闭包和目录边界。当前 `make qemu` 会明确报告尚缺的运行时环节，不会
用测试桩伪装完整系统启动成功。
