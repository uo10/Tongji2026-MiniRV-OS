# kernel/io/filesystem

- 模块负责人：B
- 当前状态：磁盘格式、Superblock、Bitmap、inode 数据层和目录项引擎已实现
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
- 路径解析和日志仍由后续独立分支实现。

## 当前目录项引擎

- 支持固定 32 字节目录项的查询、插入、移除、判空和 `.`/`..` 初始化。
- 名称长度为 1–28 字节，磁盘名称不要求以空字符结尾。
- 移除目录项时保留空槽，后续插入优先复用，不自动缩短目录。
- 目录项操作不修改 inode `link_count`，也不负责 inode 回收。
- 路径解析、创建/删除事务和链接计数更新由后续模块实现。
