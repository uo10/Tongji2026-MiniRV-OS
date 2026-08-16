# A/B 集成流程

## 当前状态

A 核心与 B I/O/文件系统已链接进同一个生产 ELF，`fs.img` 包含 `/init`、
`/sh`、`/echo`、`/cat`、`/mkdir`、`/rm` 和 `/ls`。生产 ELF 无未解析符号，
单核和四核均已通过真实 UART 整机测试。

## 启动链路

```text
entry / hart bootstrap
        ↓
uart_init_early → klog
        ↓
memory → VM → process → scheduler → interrupt/Trap
        ↓
syscall core → process syscalls
        ↓
Console → VirtIO → Buffer Cache → filesystem_init_early
        ↓
file_syscalls_register
        ↓
创建 PID 1 的可睡眠内核上下文
        ↓
filesystem_init_late
        ↓
PID 1 exec("/init")
        ↓
/init fork → 子进程 exec("/sh")
        ↓
Shell 阻塞读取 UART Console
```

`filesystem_init_late` 在 PID 1 的可睡眠上下文执行，不在早期启动或持有自旋锁的
上下文挂载文件系统。

## 用户态与 syscall 链路

用户程序将 syscall 号放入 `a7`，参数放入 `a0-a5` 并执行 `ecall`。User Trap
保存寄存器并切换到内核页表，分发器调用 A 或 B 注册的处理函数；返回值写回
Trap frame 的 `a0`，`sepc` 增加 4，最后由 `sret` 返回用户态。

`fork` 深复制地址空间并通过 B 的 `process_io_clone` 继承 fd/cwd；打开文件对象
保持共享引用和顺序偏移。`exec` 从 B VFS 读取 ELF 并原子替换地址空间，但保留
当前进程 I/O 上下文。`exit/wait` 销毁 I/O 上下文、回收地址空间和子进程。

## Shell 与文件系统

- `echo`、`cat`、`mkdir`、`rm`、`ls` 均通过 `fork + exec + wait` 执行。
- `>` 使用真实 `create/dup/close/write`；`|` 使用真实 `pipe/dup/close/read/write`。
- `cd` 修改当前 Shell 的 cwd，子进程继承 cwd。
- 目录枚举 syscall 为 19，不暴露 inode 或磁盘目录项私有布局。
- 文件系统格式 v2 提供固定 12 项物理 redo journal；文件写、create/truncate、mkdir
  和 unlink 按 `payload → commit header → home blocks → clear header` 提交。
- 启动在 bitmap/inode 可见前重放已提交事务；整机测试同时验证正常重启持久化和
  “已提交、未安装”事务的确定性恢复。
- 当前 VirtIO 尚无真实硬件 cache flush/barrier，保证范围以 QEMU 同步块请求为准。

## 验证入口

```text
make check-contracts
make kernel
make fs-image
make test-core
make test-b
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

WSL2 下 `test-core` 仍由原 PowerShell 判断逻辑驱动，通过小型 WSL 工具桥接调用
Linux RISC-V binutils 和 QEMU；桥接不替换 ELF、不伪造输出，也不改变正负用例。
