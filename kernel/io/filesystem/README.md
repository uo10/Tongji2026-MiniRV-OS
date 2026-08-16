# kernel/io/filesystem

- 模块负责人：B
- 当前状态：磁盘格式、inode、目录、路径、文件对象、命名空间和管道已实现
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

## 当前 inode 数据层

- 固定缓存 32 个内存 inode，缓存元数据使用自旋锁，每个 inode 使用睡眠锁。
- 支持 12 个直接块和 256 个一级间接块，最大文件大小为 274432 字节。
- 支持磁盘 inode 分配、引用、按偏移读写、截断、块回收和显式写回。
- 当前不提供稀疏写入；写偏移只能位于文件内部或文件末尾。
- 文件写入的数据块、inode 和 bitmap 更新由 B 私有 redo journal 统一提交。

## 当前目录项引擎

- 支持固定 32 字节目录项的查询、插入、移除、判空和 `.`/`..` 初始化。
- 名称长度为 1–28 字节，磁盘名称不要求以空字符结尾。
- 移除目录项时保留空槽，后续插入优先复用，不自动缩短目录。
- 目录项操作不修改 inode `link_count`，也不负责 inode 回收。
- 创建/删除事务和链接计数更新由后续模块实现。

## 当前路径解析层

- `path_resolve` 支持从根 inode 开始的绝对路径和从调用方 cwd 开始的相对路径。
- 重复的 `/` 会被折叠，`.` 和 `..` 通过真实目录项解析。
- 路径最多包含 127 字节；每个名称组件长度为 1–28 字节，显式长度中不得包含空字符。
- 末尾 `/` 表示目标必须是目录；普通文件后带 `/` 会返回错误。
- `path_resolve_parent` 返回最后一个组件之前的父目录、新的父目录引用、零填充名称及末尾斜杠标志。
- 路径层只负责查找，不创建、删除或回收 inode，也不修改链接计数。

## 当前文件对象和命名空间层

- 固定文件表包含 64 个 `vfs_file`，支持引用计数、访问方向和共享顺序偏移。
- 两次独立打开拥有独立偏移；`dup`/fork 增加同一对象引用并共享偏移。
- 支持普通 inode 文件、控制台对象和 512 字节 pipe 环形缓冲区。
- `vfs_open_kernel` 只接受绝对路径和普通文件；`vfs_read_at` 不改变顺序偏移。
- namespace 层实现 open、create/truncate、mkdir、unlink 和目录解析。
- namespace 睡眠锁提供运行时串行化；create/truncate、mkdir 和 unlink 通过 redo journal 提交。
- `unlink` 支持普通文件和空目录，打开文件或被引用目录返回 `EBUSY`。
