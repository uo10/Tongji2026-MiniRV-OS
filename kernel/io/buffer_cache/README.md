# kernel/io/buffer_cache

- 模块负责人：B
- 当前状态：固定容量缓存、引用计数、脏块写回、事务 pin 和并发保护已实现
- 后续建议分支：`feat/b-buffer-cache`

## 模块职责

- 实现缓冲区缓存。
- 管理缓冲区锁、脏块写回、块引用计数和日志事务期间的 pin。
- 为文件系统提供块缓存访问能力。

## 模块不负责什么

- 不实现物理内存分配器。
- 不实现进程调度器。
- 不实现文件类系统调用分发。

## 对外提供哪些接口

- `buffer_cache_system_init`
- `buffer_pin` / `buffer_unpin` 防止事务块在提交前被淘汰或普通写回。
- `buffer_write_pinned` 仅供 journal 安装 home block 使用。
- 以上文件系统接口均为 B 私有接口。

## 依赖 A 的哪些接口

- `page_alloc`
- `page_free`
- `spinlock_*`
- `sleeplock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- Host 缓存测试和 QEMU 文件系统集成测试必须通过。
- 缓冲区缓存不得暴露 B 私有结构给 A。
- 阻塞等待必须遵守 `docs/LOCKING.md`。
