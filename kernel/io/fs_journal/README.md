# kernel/io/fs_journal

- 模块负责人：B
- 当前状态：未实现
- 后续建议分支：`feat/b-fs-journal`

## 模块职责

- 实现文件系统事务或日志机制。
- 约束元数据更新的提交和恢复流程。

## 模块不负责什么

- 不实现物理页分配器。
- 不实现 Trap 和进程调度。
- 不实现用户态命令。

## 对外提供哪些接口

- 本阶段不暴露 A 可调用公共接口。
- 后续主要作为 B 文件系统内部模块使用。

## 依赖 A 的哪些接口

- `spinlock_*`
- `sleeplock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- 本阶段只声明职责。
- 日志锁顺序必须与 `docs/LOCKING.md` 保持一致。
- 不向 A 暴露 inode 或日志内部结构。

