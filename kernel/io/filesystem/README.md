# kernel/io/filesystem

- 模块负责人：B
- 当前状态：磁盘格式已定义，运行时文件系统尚未实现
- 后续建议分支：`feat/b-filesystem`

## 模块职责

- 实现超级块、磁盘布局、空闲块位图、inode、目录项和路径解析。
- 实现普通文件、目录、文件引用计数和 inode 引用计数。
- 提供供 A 的 `exec` 使用的内核文件读取接口。

## 模块不负责什么

- 不实现 ELF 装载和地址空间替换。
- 不实现 Trap 和系统调用分发器。
- 不定义 PCB。

## 对外提供哪些接口

- `filesystem_init_early`
- `filesystem_init_late`
- `vfs_open_kernel`
- `vfs_read_at`
- `vfs_close_kernel`

## 依赖 A 的哪些接口

- `page_alloc`
- `page_free`
- `spinlock_*`
- `sleeplock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- 本阶段只声明职责。
- `vfs_read_at` 只接收内核缓冲区。
- 文件系统不得直接访问用户虚拟地址。
