# kernel/core/vm

- 模块负责人：A
- 当前状态：Sv39 页表、用户地址空间深复制与用户复制已实现
- 当前分支：`feat/a-vm-clone`

## 模块职责

- 管理内核地址空间和用户地址空间。
- 创建、销毁和切换页表。
- 建立虚拟地址映射。
- 为 `fork` 深复制用户地址空间。
- 支持用户内存扩展、用户指针检查以及内核与用户空间复制。

## 模块不负责什么

- 不解析文件路径、不读取 inode、不管理文件引用。
- 不实现文件系统缓存和磁盘布局。
- 不让 B 模块直接访问用户虚拟地址。
- 不实现进程生命周期、ELF 解析或文件系统读取。
- 不复制 PCB、Trap frame 或 B 管理的进程 I/O 上下文。

## 实现方式

- 使用 Sv39 三级页表和 4 KiB 叶页。
- 内核采用物理地址等值映射，文本为 RX、只读数据为 R、数据和 RAM 为 RW。
- 映射 QEMU virt 的 CLINT、PLIC、UART 和 VirtIO MMIO 范围。
- 用户地址空间由独立根页表和 A 私有元数据页组成。
- 页表项的 RSW 位记录用户物理页所有权，销毁地址空间时一并回收。
- usercopy 逐页检查 U/R/W 权限，不直接解引用用户虚拟地址。
- Sv39 低半区最高两页分别保留给 trampoline 和每进程 Trap frame，普通用户映射和 usercopy 均不能进入该范围。
- 内核页表以固定虚拟地址额外映射 trampoline，使页表切换前后的取指地址连续。
- 用户地址空间克隆递归遍历 Sv39 页表，只复制带 U 位的 4 KiB 叶页。
- 克隆页始终取得独立物理页和所有权，并保留原 R/W/X/U 权限；源中的非拥有用户映射也会变为独立副本。
- Trap frame、trampoline 与其他 Supervisor-only 映射不会进入克隆地址空间，后续由 Trap 模块为子进程重新建立。
- 用户映射若指向物理 RAM 之外会返回 `MINIRV_EFAULT`，避免克隆过程读取 MMIO。
- 任意数据页或中间页表分配失败时销毁未完成的目标地址空间，归还全部已取得资源。

## 对外提供哪些接口

- `address_space_create`
- `address_space_destroy`
- `copy_from_user`
- `copy_to_user`
- `copy_string_from_user`

## A 私有协作接口

- `address_space_clone_user(source, result)` 为 `fork` 创建只包含用户叶页的新地址空间。
- 成功返回 `MINIRV_OK`，并把新地址空间所有权交给调用方。
- 失败时 `*result` 保持为空；无效源返回 `MINIRV_EINVAL`，非法页表或非 RAM 用户映射返回 `MINIRV_EFAULT`，内存不足返回 `MINIRV_ENOMEM`。
- 调用期间源地址空间及其用户页必须保持有效且不被修改。当前进程执行 `fork` 时天然满足这一条件。

该接口只供 A 的 VM、进程和测试代码使用，不修改 `kernel/include/api` 下的 A/B 公共契约。

## 依赖 B 的哪些接口

- `exec` 加载时依赖 `vfs_open_kernel`、`vfs_read_at` 和 `vfs_close_kernel` 读取可执行文件内容。

## 验收标准

- 4 hart 均能启用 Sv39 内核页表并继续执行。
- 内核文本、只读数据和可写数据映射权限正确。
- 地址空间创建、映射、查询和销毁后不得泄漏物理页。
- 克隆后的每个用户叶页必须与源页内容和权限一致，但物理页不同且写入互不影响。
- 稀疏映射必须保持空洞，Trap frame 和 trampoline 保留映射不得被复制。
- 4 hart 必须能并发克隆同一个稳定源地址空间并完整回收资源。
- 非 RAM 用户映射必须在读取前被拒绝。
- 内存不足发生在部分页面已复制后，所有目标页和中间页表仍必须完整回滚。
- 用户权限映射必须拒绝覆盖 trampoline 或 Trap frame 保留页。
- usercopy 支持跨页缓冲区和跨页字符串。
- 未映射、只读写入、无终止字符串和地址溢出必须返回约定错误。
- 故障注入镜像必须被反向测试识别。
- 用户地址访问只能通过 usercopy 接口完成。
- 不直接 include B 的文件系统私有头文件。

运行：

```powershell
make -C boot test-vm
make -C boot test-vm-clone
```
