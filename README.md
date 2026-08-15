# MiniRV-OS

MiniRV-OS 是一个从零实现的简化 RISC-V 教学操作系统，只参考 xv6 的设计思想，
不导入 xv6 完整源码。

当前 A/B 运行时已经形成真实生产链路：A 提供启动、内存、Sv39、同步、中断、
Trap、syscall、进程、`fork/exec/exit/wait` 和多核调度；B 提供 UART、Console、
VirtIO、Buffer Cache、文件系统、进程 I/O、文件类 syscall、用户运行时、Shell、
用户程序和 `fs.img`。系统可从生产 ELF 启动 PID 1，执行
`/init → fork → /sh`，并通过真实 syscall 完成外部命令、管道和重定向。

当前 Shell 提供 `help`、`cd` 和 `exit` 内建命令，以及镜像中的 `/echo`、
`/cat`、`/mkdir`、`/rm`、`/ls`。`echo` 不是 Shell 内建命令。

## 构建与运行

```text
make check-contracts
make kernel
make fs-image
make check-integration
make qemu CPUS=1
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

- 生产内核：`boot/build/minirv-boot.elf`
- 文件系统镜像：`fs.img`
- 默认 QEMU 配置：`virt`、`128M`、单核、VirtIO block、UART 控制台

## 回归

```text
make test-core
make test-b
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

2026-08-15 的 WSL2/QEMU 8.2.2 环境已连续完成三轮完整回归。整机测试逐条验证
Shell 输出和提示符恢复，执行 100 次连续命令，并用同一个临时镜像完成两次启动
的持久化检查。详情见 `docs/TEST_REPORT.md`。

当前文件系统没有日志，不承诺断电时的崩溃一致性；Web 与 Host Bridge 不属于
本阶段基线。
