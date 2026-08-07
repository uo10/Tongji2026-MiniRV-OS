# kernel/io/process_io

- 模块负责人：B
- 当前状态：文件描述符表、cwd 和生命周期接口已实现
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

## 当前实现

- 每个上下文使用 `page_alloc` 获得一页，包含 16 项 fd 表和 cwd 引用。
- 新上下文默认安装 fd 0 控制台输入、fd 1/2 控制台输出，cwd 为根目录。
- fd 始终分配最低空槽；关闭时先在锁内摘除，再在锁外释放文件引用。
- clone 复制独立 fd 表和 cwd 引用，但共享 `vfs_file` 和顺序偏移。
- destroy 在锁内一次性摘除资源，锁外完成关闭并归还页面。
