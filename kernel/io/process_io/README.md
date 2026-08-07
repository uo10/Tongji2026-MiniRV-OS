# kernel/io/process_io

- 模块负责人：B
- 当前状态：未实现
- 后续建议分支：`feat/b-process-io`

## 模块职责

- 管理每个进程的文件描述符表。
- 管理当前工作目录、文件引用和 inode 引用。
- 支持 `dup`、`close`、进程退出时关闭全部文件，以及 `fork` 时复制文件引用。
- 文件描述符统一引用不透明的 `struct vfs_file` 打开文件对象。

## 模块不负责什么

- 不定义 PCB 完整结构。
- 不实现 PID 分配和调度。
- 不实现用户地址空间复制。

## 对外提供哪些接口

- `process_io_create`
- `process_io_clone`
- `process_io_destroy`
- `process_io_install_file`
- `process_io_acquire_file`
- `process_io_close_file`

## 依赖 A 的哪些接口

- `page_alloc`
- `page_free`
- `spinlock_*`
- `sleeplock_*`

## 验收标准

- 本阶段只声明职责。
- `struct process_io` 内部结构完全由 B 定义。
- A 只能保存不透明指针并通过公共接口操作。
