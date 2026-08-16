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

Week 4 基线已完成三轮完整回归。在 `feat/b-fs-journal` 上，文件系统格式 v2
进一步加入固定容量物理块级 redo journal；单核和四核整机已验证普通重启持久化、
已提交事务的启动重放和日志头清理。详情见 `docs/TEST_REPORT.md`。

当前日志实现仍以 QEMU 同步 VirtIO 请求的完成顺序为保证边界，尚未提供真实硬件
flush/barrier；Web 与 Host Bridge 不属于本阶段。
