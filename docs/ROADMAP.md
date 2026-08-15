# 路线图

## 已完成：公共契约和 A/B 基础

- 公共类型、错误码、A→B 与 B→A API、用户 ABI 和边界检查。
- A：RISC-V 启动、内存、Sv39、同步、中断、内核/User Trap、syscall、进程、
  多核调度与抢占。
- B：UART、Console、VirtIO、Buffer Cache、inode/目录/路径/文件、管道、
  进程 I/O、用户运行时、Shell、用户程序和 mkfs。

## 已完成：Week 4 A/B 运行时集成

- 统一生产构建：`make kernel` 与 `make fs-image`。
- 真实启动链：`kernel_main → PID 1 → exec("/init") → fork → exec("/sh")`。
- `ecall → User Trap → syscall_dispatch → a0 → sepc + 4 → sret`。
- `fork/exec/exit/wait`，fd/cwd 继承，管道、`dup` 共享偏移和资源回收。
- UART 中断、Console 唤醒和 Shell 阻塞读取。
- 文件系统目录枚举 ABI 与 `/ls`；外部命令、重定向和管道闭环。
- 单核与四核生产整机测试、100 次连续命令和同镜像重启持久化。
- 2026-08-15 连续三轮完整回归通过。

当前候选冻结点为 `chore/shared-interface-directory-enumeration` 工作树；只有人工
确认后才能提交、打标签或形成 `week4-baseline`。

## 后续工作（不属于 Week 4 冻结条件）

- VirtIO 中断驱动请求的进一步完善。
- 文件系统日志、断电一致性与崩溃恢复。
- 更完整的资源可观测性与长期压力测试。
- Web/Host Bridge 展示层。

不得为后续测试临时加入生产版 `sysinfo`、固定输出或测试桩。
