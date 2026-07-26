# 成员 B 职责

成员 B 负责 MiniRV-OS 的设备输入输出、存储、文件系统、用户程序和后续演示前端。

## UART 与控制台

- 目录：`kernel/io/uart/`、`kernel/io/console/`
- 后续分支：`feat/b-uart`、`feat/b-console`
- 职责：UART 初始化、字符发送接收、UART 中断、控制台输入缓冲区、回车、退格、Ctrl 组合键、控制台读写和内核日志底层输出。
- 必须向 A 提供：`uart_init_early`、`uart_put_char`、`console_system_init`、`console_read`、`console_write`。

## 块设备与缓冲区

- 目录：`kernel/io/block/`、`kernel/io/buffer_cache/`
- 后续分支：`feat/b-block-device`、`feat/b-buffer-cache`
- 职责：QEMU VirtIO 块设备驱动、磁盘块读写、磁盘中断、缓冲区缓存、缓冲区锁、脏块写回和块引用管理。

## 文件系统

- 目录：`kernel/io/filesystem/`、`kernel/io/fs_journal/`、`mkfs/`
- 后续分支：`feat/b-filesystem`、`feat/b-fs-journal`
- 职责：超级块、磁盘布局、空闲块位图、inode、目录项、路径解析、普通文件、目录、引用计数、事务或日志和镜像制作工具。

## 进程 I/O 上下文

- 目录：`kernel/io/process_io/`
- 后续分支：`feat/b-process-io`
- 职责：文件描述符表、当前工作目录、文件引用、inode 引用、`dup`、`close`、进程退出关闭全部文件和 `fork` 复制文件引用。
- `struct process_io` 的内部结构完全由 B 定义，A 只能保存不透明指针。

## 文件类系统调用

- 目录：`kernel/io/file_syscalls/`
- 后续分支：`feat/b-file-syscalls`
- 职责：`read`、`write`、`open`、`close`、`create`、`unlink`、`mkdir`、`chdir`、`dup`、`pipe`、`fstat`。
- B 通过 A 的 `syscall_register` 注册处理函数，通过 A 的参数读取接口获取参数。

## 用户程序与 Shell

- 目录：`user/`
- 后续分支：`feat/b-user-runtime`、`feat/b-user-shell`
- 职责：用户态启动代码、系统调用封装、基础库、`init`、Shell、基础命令和用户程序打包。

## 当前阶段

- 当前允许实现 inode、目录、路径解析、进程 I/O、文件类系统调用、用户运行时和 Shell。
- 文件系统日志和崩溃恢复后置到独立 `feat/b-fs-journal` 分支。
- 不创建 `demo-server/` 或 `web/`。
- 不实现启动、页表、进程调度、Trap 或系统调用分发器。
- 不访问 A 私有结构。
- 不通过临时 `extern` 绕过公共接口。
