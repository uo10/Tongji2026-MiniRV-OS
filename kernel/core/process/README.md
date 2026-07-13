# kernel/core/process

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-process`

## 模块职责

- 定义 PCB、PID、进程状态和父子关系。
- 管理内核栈、用户地址空间和进程生命周期。
- 实现 `fork`、`exit`、`wait`、`kill`、`sleep/wakeup`。
- 实现 `exec` 的进程替换和地址空间部分。

## 模块不负责什么

- 不定义文件描述符表内部结构。
- 不定义 inode、file 或当前工作目录结构。
- 不实现文件类系统调用的具体行为。

## 对外提供哪些接口

- `process_system_init`
- `process_create_first_user`
- `process_current`
- `process_current_address_space`
- `process_current_io`
- `process_current_id`
- `process_sleep`
- `process_wakeup`
- `process_fork`
- `process_exit`
- `process_wait`

## 依赖 B 的哪些接口

- `process_io_create`
- `process_io_clone`
- `process_io_destroy`
- `vfs_open_kernel`
- `vfs_read_at`
- `vfs_close_kernel`

## 验收标准

- 本阶段只声明公共接口。
- PCB 内只保存 `struct process_io *io` 这样的不透明指针。
- B 不得直接访问 PCB 字段。

