# kernel/io/file_syscalls

- 模块负责人：B
- 当前状态：已实现
- 实现分支：`feat/b-file-syscalls`

## 模块职责

- 实现 `read`、`write`、`open`、`close`、`create`、`unlink`、`mkdir`、`chdir`、`dup`、`pipe`、`fstat`、`readdir`。
- 将文件类系统调用注册到 A 的系统调用分发器。

## 模块不负责什么

- 不实现系统调用号读取和分发表调度。
- 不实现 Trap 入口。
- 不直接访问 PCB 私有字段。

## 对外提供哪些接口

- `file_syscalls_register`

## 依赖 A 的哪些接口

- `syscall_register`
- `syscall_get_i32`
- `syscall_get_address`
- `process_current_io`
- `copy_from_user`
- `copy_to_user`

## 语义与边界

- `read`、`write` 使用 256 字节内核缓冲分块，并仅通过
  `copy_from_user` / `copy_to_user` 访问用户内存。
- 路径最长 127 字节（另含结尾 `\0`）；空路径返回 `EINVAL`。
- 路径按字节安全复制到首个 `\0`，因此允许短字符串位于用户映射末端。
- `readdir(path, index, entry)` 的逻辑索引跳过 `.`、`..` 和空槽；
  返回 `1` 表示一项、`0` 表示结束、负数表示错误。输出只包含公共
  文件类型、名字长度和 32 字节名字缓冲，不泄露 inode 或磁盘目录项。
- `create` 创建或截断普通文件，并以可读写模式返回文件描述符。
- `dup` 共享同一文件对象及偏移；`pipe` 原子占用两个描述符。
- `chdir` 只接受目录；`unlink` 的打开文件、当前工作目录保护由
  namespace/inode 层统一执行。
- 控制台继续固定映射为新进程的 `0/1/2`，通用设备 inode 暂不实现。
- 注册过程中任何失败均原样返回负错误码，由启动方中止启动。

## 初始化顺序

1. A 初始化系统调用分发表、进程和地址空间。
2. B 完成块设备、文件系统与控制台初始化。
3. 调用 `file_syscalls_register()`。
4. 创建首个进程的 `process_io` 并挂入 PCB。
