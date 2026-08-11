# 路线图

## 已完成：公共准备

- `main` 保存最小仓库基线。
- `chore/shared-kernel-contracts` 建立 A/B 目录边界、公共接口和契约检查。
- 公共接口变更继续使用 `chore/shared-interface-*` 分支并由双方评审。

## 已完成：A 核心基础

- `feat/a-boot`：RISC-V 启动、BSS、M→S 和多 hart。
- `feat/a-memory`、`feat/a-vm`：物理页、Sv39、用户复制和地址空间。
- `feat/a-sync`、`feat/a-sleeplock`：自旋锁、中断嵌套和睡眠锁。
- `feat/a-interrupt`、`feat/a-trap`、`feat/a-user-trap`：时钟、PLIC、内核与用户 Trap。
- `feat/a-syscall-core`：系统调用注册、参数获取和分发。
- `feat/a-process`、`feat/a-process-lifecycle`：PCB、sleep/wakeup、exit/wait 和回收。
- `feat/a-scheduler`、`feat/a-preemption`：多核调度、迁移和用户态时钟抢占。
- `feat/a-vm-clone`：用户地址空间深复制和失败回滚。

## 已完成：B 设备、文件系统与用户态

- UART、Console、VirtIO 块设备和 Buffer Cache。
- Superblock、Bitmap、inode、目录、路径、文件对象、管道和命名空间。
- 进程 I/O 上下文和 11 个文件类系统调用。
- freestanding 用户运行时、`init`、Shell、基础命令和 mkfs 镜像打包。
- B 的 Host/QEMU/持久化验收基线为
  `chore/shared-interface-week2-acceptance`。

## 当前：A/B 运行时集成

- 分支：`chore/shared-interface-a-b-runtime-integration`。
- 保留双方独立历史并统一公共契约、RISC-V ABI、构建入口和测试入口。
- `make kernel` 构建 A 核心 ELF 与 B 全部生产对象。
- `make check-integration` 验证符号闭包、接口所有权和私有 include 边界。
- 本阶段不实现 `fork`、`exec` 或首进程，不把 B 测试桩带入生产构建。

## A 下一阶段

1. `feat/a-fork`：接入 `process_io` 生命周期并实现父子返回语义。
2. `feat/a-exec`：ELF64 校验、段加载、用户栈和地址空间原子替换。
3. `feat/a-first-user`：创建 `/init`，注册进程类系统调用并完成启动编排。
4. `feat/a-klog`：通过 B 的 UART 实现 panic、格式化日志和日志级别。
5. `feat/a-system-integration`：真实 `make qemu` 与 Shell 端到端验收。

## 尚未完成

- `fork` 与非空 `process_io` 的 create/clone/destroy 生命周期。
- ELF `exec`、首个用户进程和 `/init → /sh` 正式运行链路。
- 进程类系统调用注册、孤儿托管和系统回收者。
- 内核日志以及完整启动错误处理。
- VirtIO 中断驱动请求、文件系统日志和崩溃恢复。
- 完整 QEMU Shell、命令泄漏、重启持久化的真实内核验收。
- 前端和 Host Bridge。
