# 公共接口契约

返回值统一约定：

- `0` 表示成功。
- 负数表示 `kernel/include/base/error.h` 中的错误码。
- 非负数可以表示 PID、文件描述符、读取字节数等有效结果。

## A 提供给 B 的核心接口

### 内存接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `memory_system_init` | A | A 启动流程 | 无 | 无 | 不转移 | 否 | 否 | 否 |
| `page_alloc` | A | A/B | 无 | 成功返回页指针，失败返回空指针 | 调用方获得整页所有权 | 否 | 否 | 允许不持锁；外部锁下调用必须避免递归分配 |
| `page_free` | A | A/B | `page`：由 `page_alloc` 返回的页 | 无 | 调用方释放所有权 | 否 | 否 | 允许不持锁；不得释放仍被其他锁保护对象引用的页 |
| `memory_total_pages` | A | A/B | 无 | 总物理页数 | 不转移 | 否 | 否 | 允许 |
| `memory_free_pages` | A | A/B | 无 | 空闲物理页数 | 不转移 | 否 | 否 | 允许 |
| `address_space_create` | A | A | 无 | 新地址空间或空指针 | 调用方获得地址空间所有权 | 可能 | 否 | 不允许持自旋锁 |
| `address_space_destroy` | A | A | `space`：地址空间 | 释放地址空间 | 调用方交出所有权 | 可能 | 否 | 不允许持自旋锁 |

### 用户复制接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `copy_from_user` | A | A/B | `space`、`kernel_destination`、`user_source`、`length` | `0` 或负数错误码 | 不转移，写入内核缓冲区 | 否 | 否 | 允许持不会阻塞的锁；缓冲区必须稳定 |
| `copy_to_user` | A | A/B | `space`、`user_destination`、`kernel_source`、`length` | `0` 或负数错误码 | 不转移，写入用户地址空间 | 否 | 否 | 允许持不会阻塞的锁；源缓冲区必须稳定 |
| `copy_string_from_user` | A | A/B | `space`、`kernel_destination`、`user_source`、`maximum_length` | `0` 或负数错误码 | 不转移，写入内核字符串缓冲区 | 否 | 否 | 允许持不会阻塞的锁；目标缓冲区必须稳定 |

### 同步接口

`struct spinlock` 和 `struct sleeplock` 的存储由调用方持有，布局定义在公共
头文件中。结构字段只供 A 的同步实现维护；B 只能通过下列函数操作锁。

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `spinlock_init` | A | A/B | `lock`、`name` | 无 | 调用方持有锁对象存储 | 否 | 否 | 初始化时不应持同一把锁 |
| `spinlock_acquire` | A | A/B | `lock` | 无 | 调用方获得锁 | 否 | 否 | 不允许重复获取同一把锁 |
| `spinlock_release` | A | A/B | `lock` | 无 | 调用方释放锁 | 否 | 否 | 必须持有该锁 |
| `spinlock_holding` | A | A/B | `lock` | 非零表示当前 CPU 持有 | 不转移 | 否 | 否 | 允许 |
| `sleeplock_init` | A | A/B | `lock`、`name` | 无 | 调用方持有锁对象存储 | 否 | 否 | 初始化时不应持同一把锁 |
| `sleeplock_acquire` | A | A/B | `lock` | 无 | 调用方获得睡眠锁 | 是 | 否 | 不允许持自旋锁 |
| `sleeplock_release` | A | A/B | `lock` | 无 | 调用方释放睡眠锁 | 否 | 否 | 必须持有该睡眠锁 |

### 进程接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `process_system_init` | A | A 启动流程 | 无 | 无 | 不转移 | 否 | 否 | 否 |
| `process_create_first_user` | A | A 启动流程 | 无 | 无 | A 创建首个进程 | 可能 | 可能通过文件系统读取 | 不允许持自旋锁 |
| `process_current` | A | A/B | 无 | 当前进程指针 | 不转移，不得保存为长期引用 | 否 | 否 | 允许 |
| `process_current_address_space` | A | A/B | 无 | 当前地址空间指针 | 不转移 | 否 | 否 | 允许 |
| `process_current_io` | A | A/B | 无 | 当前 `process_io` 指针 | 不转移，内部归 B 管理 | 否 | 否 | 允许短暂持锁读取，不得跨睡眠保存 |
| `process_current_id` | A | A/B | 无 | 当前 PID | 不转移 | 否 | 否 | 允许 |
| `process_sleep` | A | A/B | `channel`、当前持有的 `spinlock` | 无 | 不转移 | 是 | 否 | 必须按约定持有传入锁，函数内部释放并恢复 |
| `process_wakeup` | A | A/B | `channel` | 无 | 不转移 | 否 | 否 | 允许，但不得持可能导致反向等待的锁 |
| `process_fork` | A | 系统调用核心 | 无 | 子进程 PID 或负数错误码 | A 创建进程，B 克隆 I/O 上下文 | 可能 | 可能因文件引用操作触发 I/O | 不允许持自旋锁 |
| `process_exit` | A | 系统调用核心 | `status` | 不返回到用户态 | A 销毁地址空间，B 销毁 I/O 上下文 | 可能 | 可能因关闭文件触发 I/O | 不允许持进程自旋锁调用 `process_io_destroy` |
| `process_wait` | A | 系统调用核心 | `user_status_address` | 子进程 PID、`0` 或负数错误码 | 不转移 | 是 | 否 | 不允许持自旋锁 |

### 进程类系统调用用户 ABI

系统调用编号定义在 `user/include/syscall_ids.h`。本表冻结用户态可见参数和
返回语义；用户运行时封装由 B 在 `user/` 私有目录实现。

| 系统调用 | 编号 | 实现方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `fork` | `1` | A | 无 | 父进程返回子 PID，子进程返回 `0`，失败返回负数错误码 | A 创建子进程并复制地址空间；B 通过公共接口复制 I/O 引用 | 是 | 可能 | 不允许持自旋锁 |
| `exit` | `2` | A | `status` | 不返回 | 进程资源进入退出与父进程回收流程 | 是 | 可能因关闭文件触发 I/O | 不允许持自旋锁 |
| `wait` | `3` | A | 可为空的用户状态地址 | 返回子 PID，失败返回负数错误码 | 成功时调用进程取得并完成子进程回收责任 | 是 | 否 | 不允许持自旋锁 |
| `exec` | `4` | A | `path`、空指针结尾的 `argv` | 成功后进入新映像，失败返回负数错误码 | 成功时当前进程取得新地址空间，旧地址空间被销毁 | 是 | 是 | 不允许持自旋锁 |
| `kill` | `18` | A | `pid`：正数目标 PID | 首次或重复标记有效目标均返回 `0`；非法、已退出、不存在或 PID 1 目标返回负数错误码 | 不转移资源，仅设置目标 PCB 的终止请求；最终资源仍由父进程或 PID 1 回收 | 否 | 否 | 用户入口不得持自旋锁；实现只短暂获取目标 PCB 锁 |

### 调度接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `scheduler_system_init` | A | A 启动流程 | 无 | 无 | 不转移 | 否 | 否 | 否 |
| `scheduler_run` | A | A 启动流程 | 无 | 通常不返回 | 调度器接管 CPU | 是 | 否 | 否 |
| `scheduler_yield` | A | A/B | 无 | 无 | 不转移 | 是 | 否 | 不允许持普通自旋锁 |

### Trap 接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `trap_system_init` | A | A 启动流程 | 无 | 无 | 不转移 | 否 | 否 | 否 |
| `trap_cpu_init` | A | A 每 CPU 初始化 | 无 | 无 | 不转移 | 否 | 否 | 否 |
| `trap_handle_user` | A | Trap 入口 | 无 | 无 | 不转移 | 可能经系统调用睡眠 | 可能经系统调用 I/O | 由 Trap 框架控制 |
| `trap_handle_kernel` | A | Trap 入口 | 无 | 无 | 不转移 | 否 | 否 | 由 Trap 框架控制 |
| `trap_return_to_user` | A | Trap 返回路径 | 无 | 不返回到内核调用点 | 不转移 | 否 | 否 | 否 |

### 系统调用核心接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `syscall_system_init` | A | A 启动流程 | 无 | 无 | 初始化系统调用表 | 否 | 否 | 否 |
| `syscall_dispatch` | A | Trap 模块 | 无 | 无 | 不转移 | 取决于处理函数 | 取决于处理函数 | 不允许调用方持外部锁 |
| `syscall_register` | A | B 初始化 | `syscall_id`、`handler` | `0` 或负数错误码 | 系统调用表记录函数指针，处理函数所有权不转移 | 否 | 否 | 初始化期调用，不持外部锁 |
| `syscall_get_i32` | A | 系统调用处理函数 | `argument_index`、`value` | `0` 或负数错误码 | 写入调用方提供的输出参数 | 否 | 否 | 允许 |
| `syscall_get_address` | A | 系统调用处理函数 | `argument_index`、`value` | `0` 或负数错误码 | 写入调用方提供的输出参数 | 否 | 否 | 允许 |
| `syscall_get_string` | A | 系统调用处理函数 | `argument_index`、`buffer`、`maximum_length` | `0` 或负数错误码 | 写入调用方缓冲区 | 否 | 否 | 缓冲区锁必须不阻塞 |

## B 提供给 A 的输入输出接口

### 控制台接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `uart_init_early` | B | A 启动流程 | 无 | 无 | 初始化 UART 设备 | 否 | 是 | 启动早期调用，不持锁 |
| `uart_put_char` | B | A 日志模块 | `character` | 无 | 不转移 | 否 | 是 | 允许 panic/早期路径调用，普通路径避免在自旋锁下长时间输出 |
| `uart_handle_interrupt` | B | A Trap/外部中断分发 | 无 | 无 | 不转移；A 保留 PLIC claim/complete 责任，B 只消费 UART 接收数据 | 否 | 是 | 仅允许在 UART 外部中断上下文中调用；调用方不得持自旋锁 |
| `console_system_init` | B | A 启动流程 | 无 | 无 | 初始化控制台状态 | 否 | 是 | 不持外部锁 |
| `console_read` | B | 文件类系统调用或 A 测试路径 | `user_destination`、`length` | 读取字节数或负数错误码 | 不转移，写入用户缓冲区 | 是 | 是 | 不允许持自旋锁 |
| `console_write` | B | 文件类系统调用或 A 日志桥接路径 | `user_source`、`length` | 写入字节数或负数错误码 | 不转移，读取用户缓冲区 | 可能 | 是 | 不允许持自旋锁 |

`uart_handle_interrupt` 不读取、声明或完成 PLIC 中断源。A 必须先确认 claim
结果为 UART 源，调用该函数消费当前可用字符，并在函数返回后完成同一个 PLIC
中断源。该函数可以获取 B 的控制台自旋锁并唤醒等待输入的进程，但不得睡眠。

### 存储初始化接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `block_device_system_init` | B | A 启动流程 | 无 | `0` 或负数错误码 | 初始化块设备 | 否 | 是 | 不持外部锁 |
| `block_device_capacity_blocks` | B | B 缓存与文件系统 | 无 | 初始化前为 `0`，否则为文件系统块数 | 不转移资源 | 否 | 否 | 允许，但调用方无需持锁 |
| `block_device_read` | B | B 缓冲区缓存 | `block_number`、内核目标缓冲区 | `0` 或负数错误码 | 调用方保留缓冲区所有权 | 当前否 | 是 | 不允许持自旋锁 |
| `block_device_write` | B | B 缓冲区缓存 | `block_number`、内核源缓冲区 | `0` 或负数错误码 | 调用方保留缓冲区所有权 | 当前否 | 是 | 不允许持自旋锁 |
| `buffer_cache_system_init` | B | A 启动流程 | 无 | `0` 或负数错误码 | 初始化块缓存 | 否 | 可能 | 不持外部锁 |
| `filesystem_init_early` | B | A 启动流程 | 无 | `0` 或负数错误码 | 初始化不可睡眠的文件系统状态 | 否 | 可能 | 不持外部锁 |
| `filesystem_init_late` | B | 第一个可睡眠进程上下文 | 无 | `0` 或负数错误码 | 完成可睡眠的文件系统初始化 | 是 | 是 | 不允许持自旋锁 |

### 内核文件读取接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `vfs_open_kernel` | B | A 的 `exec` | `path`、`result` | `0` 或负数错误码 | 成功后返回新文件引用，调用方必须关闭 | 是 | 是 | 不允许持自旋锁 |
| `vfs_read_at` | B | A 的 `exec` | `file`、`kernel_buffer`、`length`、`offset` | 读取字节数或负数错误码 | 不转移文件引用，写入内核缓冲区 | 是 | 是 | 不允许持自旋锁 |
| `vfs_close_kernel` | B | A 的 `exec` | `file` | 无 | 调用方释放文件引用 | 可能 | 可能 | 不允许持自旋锁 |

### 进程 I/O 接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `process_io_create` | B | A 进程创建 | 无 | 新 I/O 上下文或空指针 | A 获得不透明上下文指针，内部资源归 B 管理 | 可能 | 否 | 不允许持自旋锁 |
| `process_io_clone` | B | A 的 `fork` | `source` | 新 I/O 上下文或空指针 | 成功后复制文件和当前目录引用 | 可能 | 可能 | 不允许持自旋锁 |
| `process_io_destroy` | B | A 的 `exit` 或创建失败回滚 | `io` | 无 | A 交出 I/O 上下文，B 关闭全部文件并释放当前目录 | 可能 | 可能 | 不允许持进程自旋锁 |
| `process_io_install_file` | B | B 文件系统调用 | `io`、`vfs_file` | 文件描述符或负数错误码 | 成功后 I/O 上下文接管文件引用；失败时调用者仍持有 | 可能 | 否 | 不允许持自旋锁 |
| `process_io_acquire_file` | B | B 文件系统调用 | `io`、`descriptor` | 新 `vfs_file` 引用或空指针 | 调用者获得新文件引用，使用后必须释放 | 否 | 否 | 允许短暂持锁，但不得跨睡眠保存锁 |
| `process_io_close_file` | B | B 文件系统调用或 A 回收路径 | `io`、`descriptor` | `0` 或负数错误码 | 描述符槽释放，文件引用减少 | 可能 | 可能 | 不允许持自旋锁 |

### 文件系统调用注册接口

| 接口 | 实现方 | 调用方 | 参数 | 返回值 | 所有权 | 可能睡眠 | 可能 I/O | 持锁调用 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `file_syscalls_register` | B | A 启动流程 | 无 | `0` 或负数错误码 | 将 B 的处理函数注册到 A 的分发表 | 否 | 否 | 初始化期调用，不持外部锁 |

## 文件系统调用用户 ABI

系统调用编号定义在 `user/include/syscall_ids.h`，打开标志、文件类型和
`struct minirv_file_stat` 定义在 `user/include/file.h`。

| 系统调用 | 参数 | 成功返回 | 主要错误 |
| --- | --- | --- | --- |
| `read` | `fd, buffer, length` | 读取字节数 | `EBADF`, `EACCES`, `EFAULT` |
| `write` | `fd, buffer, length` | 写入字节数 | `EBADF`, `EACCES`, `EFAULT`, `EPIPE` |
| `open` | `path, flags` | 新 fd | `ENOENT`, `EISDIR`, `EMFILE`, `ENFILE` |
| `close` | `fd` | `0` | `EBADF` |
| `create` | `path` | 新的可读写 fd | `EISDIR`, `ENOSPC`, `EMFILE`, `ENFILE` |
| `unlink` | `path` | `0` | `ENOENT`, `ENOTEMPTY`, `EBUSY` |
| `mkdir` | `path` | `0` | `EEXIST`, `ENOSPC` |
| `chdir` | `path` | `0` | `ENOENT`, `ENOTDIR` |
| `dup` | `fd` | 新 fd | `EBADF`, `EMFILE` |
| `pipe` | `fds[2]` | `0` | `EMFILE`, `ENFILE`, `EFAULT` |
| `fstat` | `fd, stat` | `0` | `EBADF`, `EFAULT` |

本阶段通用设备 inode 不对用户开放。`process_io_create` 默认安装 fd 0
为控制台输入、fd 1 和 fd 2 为控制台输出。

## 用户运行时 ABI

- 用户程序只包含 `user/include/` 下的 ABI 头文件，不包含内核头文件。
- `user/include/runtime.h` 提供带 `minirv_` 前缀的系统调用和最小基础库接口。
- `user/include/limits.h` 冻结入口地址、栈对齐、命令长度、参数数量和管道级数。
- 系统调用寄存器约定为 `a7=编号`、`a0-a5=参数`、`a0=返回值`。
- `exec(path, argv)` 本阶段要求绝对路径；参数数组以空指针结束。
- 用户态运行时不提供宿主 libc、动态链接、堆分配或浮点运行时。
