# A/B 集成流程

## 当前集成状态

- A 的核心 ELF 与 B 的全部生产对象已经可以在同一工具链和公共头文件下构建。
- `tests/contracts/run_runtime_integration_checks.ps1` 验证双方符号闭包、必需接口、
  私有 include 边界和过渡测试辅助清理。
- 当前尚未把 B 初始化流程接入 `kernel_main`，也未实现 `fork`、ELF `exec` 和
  `/init` 创建，因此以下流程仍是后续功能分支的执行契约。

## 系统启动

```text
A：建立启动环境
        ↓
B：uart_init_early
        ↓
A：初始化内核日志
        ↓
A：memory_system_init
        ↓
A：初始化地址空间
        ↓
A：process_system_init
        ↓
A：trap_system_init
        ↓
A：syscall_system_init
        ↓
B：console_system_init
        ↓
B：block_device_system_init
        ↓
B：buffer_cache_system_init
        ↓
B：filesystem_init_early
        ↓
B：file_syscalls_register
        ↓
B：在首个可睡眠上下文调用 filesystem_init_late
        ↓
A：process_create_first_user
        ↓
A：scheduler_run
```

`filesystem_init_late` 必须在第一次 `process_io_create` 和
`vfs_open_kernel` 之前，于首个可睡眠内核上下文中调用。

## fork

```text
A：创建子进程
        ↓
A：复制地址空间
        ↓
A：调用 B 的 process_io_clone
        ↓
A：将返回的 process_io 保存到子进程
        ↓
A：将子进程设为 RUNNABLE
```

## exit

```text
A：将进程标记为退出中
        ↓
A：取出 process_io
        ↓
A：调用 B 的 process_io_destroy
        ↓
A：释放地址空间
        ↓
A：进入 ZOMBIE 状态
        ↓
A：唤醒父进程
```

调用 `process_io_destroy` 时不得持有进程自旋锁。

## 文件系统调用

```text
用户程序发起 open
        ↓
A：Trap 进入内核
        ↓
A：syscall_dispatch
        ↓
B：sys_open 处理函数
        ↓
B：通过 A 的 syscall_get_string 获取路径
        ↓
B：打开文件
        ↓
B：通过 A 的 process_current_io 获取当前 I/O 上下文
        ↓
B：process_io_install_file
        ↓
返回文件描述符
```

## exec

```text
用户程序发起 exec
        ↓
A：获取路径参数
        ↓
A：调用 B 的 vfs_open_kernel
        ↓
A：调用 B 的 vfs_read_at 读取 ELF
        ↓
A：创建新地址空间
        ↓
A：加载程序段
        ↓
A：关闭 vfs_file
        ↓
A：替换进程地址空间
```

A 负责 ELF、地址空间和进程替换；B 只负责从文件系统读取数据。

传给 `vfs_open_kernel` 的路径必须是绝对路径。该接口只打开普通文件，
`vfs_read_at` 不修改文件对象的顺序读写偏移。

## 用户程序入口与系统调用约定

- 用户 ELF 为 RISC-V 64 位小端静态 ELF，推荐加载基址为 `0x10000`。
- `_start` 是 ELF 入口；进入时 `a0=argc`、`a1=argv`，`sp` 按 16 字节对齐。
- `argv[argc]` 必须为空指针，参数数量不得超过
  `MINIRV_USER_MAX_ARGUMENTS`。
- 用户态发起系统调用时，`a7` 保存系统调用号，`a0-a5` 保存最多六个参数，
  返回值从 `a0` 取得。
- `fork` 在父进程返回子 PID、在子进程返回 0；成功的 `exec` 和 `exit`
  不返回；`wait` 返回被回收的子进程 PID并写回退出状态。
- 首个用户进程加载 `/init`。A 负责 ELF 段、BSS、用户栈和地址空间替换；
  B 负责构建 ELF 并将其写入文件系统镜像。

## 文件系统调用 ABI

- `open(path, flags)` 只打开已有对象，flags 由 `user/include/file.h` 定义。
- `create(path)` 创建或截断普通文件并返回可读写描述符。
- `unlink(path)` 删除普通文件或空目录；打开文件和 cwd 返回 `MINIRV_EBUSY`。
- `mkdir(path)` 创建目录，`chdir(path)` 替换当前进程 cwd。
- `dup(fd)` 与 fork 一样共享打开文件对象及顺序偏移。
- `pipe(fds)` 向用户数组写回读端和写端描述符。
- `fstat(fd, stat)` 写回固定 32 字节的 `struct minirv_file_stat`。
