# kernel/core/vm

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-vm`

## 模块职责

- 管理内核地址空间和用户地址空间。
- 创建、销毁和切换页表。
- 建立虚拟地址映射。
- 支持用户内存扩展、用户指针检查以及内核与用户空间复制。

## 模块不负责什么

- 不解析文件路径、不读取 inode、不管理文件引用。
- 不实现文件系统缓存和磁盘布局。
- 不让 B 模块直接访问用户虚拟地址。

## 对外提供哪些接口

- `address_space_create`
- `address_space_destroy`
- `copy_from_user`
- `copy_to_user`
- `copy_string_from_user`

## 依赖 B 的哪些接口

- `exec` 加载时依赖 `vfs_open_kernel`、`vfs_read_at` 和 `vfs_close_kernel` 读取可执行文件内容。

## 验收标准

- 本阶段只声明公共契约。
- 后续实现必须保证用户地址访问只能通过 usercopy 接口完成。
- 不直接 include B 的文件系统私有头文件。

