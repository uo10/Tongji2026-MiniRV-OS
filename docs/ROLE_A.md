# 成员 A 职责

成员 A 负责 MiniRV-OS 的内核核心机制。

## 启动与体系结构

- 目录：`boot/`、`kernel/core/arch/riscv/`
- 后续分支：`feat/a-boot`
- 职责：RISC-V 内核入口、启动栈、BSS 清零、Machine Mode 初始化、Supervisor Mode 切换、CSR 配置、链接脚本、多核 hart 初始化和内核主初始化流程。

## 物理内存与虚拟内存

- 目录：`kernel/core/memory/`、`kernel/core/vm/`
- 后续分支：`feat/a-memory`、`feat/a-vm`
- 职责：物理页分配释放、内核地址空间、用户地址空间、页表生命周期、虚拟地址映射、用户内存扩展、用户指针检查和用户复制。
- 必须向 B 提供：`page_alloc`、`page_free`、`copy_from_user`、`copy_to_user`、`copy_string_from_user`。

## 同步与中断基础

- 目录：`kernel/core/sync/`、`kernel/core/interrupt/`
- 后续分支：`feat/a-sync`、`feat/a-interrupt`
- 职责：自旋锁、睡眠锁、中断开关、CPU 中断嵌套状态、时钟中断、PLIC 初始化和 sleep/wakeup 基础机制。

## Trap 与系统调用核心

- 目录：`kernel/core/trap/`、`kernel/core/syscall/`
- 后续分支：`feat/a-trap`、`feat/a-syscall-core`
- 职责：异常入口、中断分发、用户态返回、系统调用号读取、参数获取、分发表和处理函数注册机制。
- A 只实现分发框架，B 实现文件类系统调用处理函数。

## 进程与调度

- 目录：`kernel/core/process/`、`kernel/core/scheduler/`
- 后续分支：`feat/a-process`、`feat/a-scheduler`
- 职责：PCB、PID、进程状态、内核栈、用户地址空间、上下文切换、调度器、`fork`、`exit`、`wait`、`kill`、`sleep/wakeup`、父子进程关系、僵尸进程回收和 `exec` 的进程地址空间部分。
- A 的 PCB 只保存 `struct process_io *io`，不直接实现文件描述符、inode 或文件系统。

## 内核日志

- 目录：`kernel/core/klog/`
- 后续分支：`feat/a-boot`
- 职责：`panic`、内核格式化日志、启动日志和调试日志级别。
- 日志底层输出调用 B 的 `uart_put_char`。

## 禁止事项

- 不实现 UART、控制台、块设备、缓冲区、文件系统、文件系统调用、Shell 或前端。
- 不访问 B 私有结构。
- 不通过临时 `extern` 绕过公共接口。

