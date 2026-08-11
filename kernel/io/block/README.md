# kernel/io/block

- 模块负责人：B
- 当前状态：QEMU legacy VirtIO-MMIO 同步块读写已实现
- 后续建议分支：`feat/b-block-device`

## 模块职责

- 实现 QEMU VirtIO 块设备驱动。
- 实现磁盘块读写和磁盘中断设备逻辑。

## 模块不负责什么

- 不实现页表和物理页分配器。
- 不实现文件系统路径解析。
- 不实现系统调用分发器。

## 对外提供哪些接口

- `block_device_system_init`
- `block_device_capacity_blocks`
- `block_device_read`
- `block_device_write`

## 依赖 A 的哪些接口

- `page_alloc`
- `page_free`
- `spinlock_*`
- `sleeplock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- 当前实现使用同步轮询；中断驱动和请求睡眠等待留待后续设备集成分支。
- QEMU 块读写、空间耗尽和持久化测试必须通过。
- 块设备不得访问 A 私有进程或中断结构。
- 设备 DMA 缓冲区所有权必须在实现前写入接口文档。
