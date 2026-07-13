# kernel/io/block

- 模块负责人：B
- 当前状态：未实现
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

## 依赖 A 的哪些接口

- `page_alloc`
- `page_free`
- `spinlock_*`
- `sleeplock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- 本阶段只声明职责。
- 块设备不得访问 A 私有进程或中断结构。
- 设备 DMA 缓冲区所有权必须在实现前写入接口文档。

