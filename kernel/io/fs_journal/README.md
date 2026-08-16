# kernel/io/fs_journal

- 模块负责人：B
- 实现分支：`feat/b-fs-journal`
- 当前状态：固定容量物理块级 redo journal 已实现

## 实现范围

- 文件系统格式 v2 在 bitmap 与 data 区之间保留 13 个块：1 个提交头、12 个 payload。
- create/truncate、mkdir、unlink 和普通文件写入使用单写事务。
- 同一事务对同一 home block 去重，日志记录数据块和元数据块的完整 1024 字节镜像。
- payload 先落盘，带 CRC32 的提交头后落盘，再安装 home blocks，最后清空提交头。
- 启动时在 bitmap/inode 初始化前恢复有效事务；提交头或 payload 损坏时返回 `EIO`，不静默挂载。
- 活跃事务中的 Buffer Cache 块会被 pin，提交前不能被淘汰或普通 flush 提前写回。

## 内部接口

- `journal_system_init`
- `journal_begin`
- `journal_mark_dirty`
- `journal_commit`
- `journal_abort`

这些接口仅供 B 的文件系统内部使用，不向 A 或用户 ABI 暴露日志结构。

## 当前限制

- 全局日志睡眠锁只允许一个写事务，优先保证正确性而非并行吞吐。
- 单次事务最多包含 12 个不同磁盘块；用户写入当前按 256 字节内核传输块分别提交。
- VirtIO 同步请求保证当前 QEMU 测试中的完成顺序，但尚无真实硬件 flush/barrier 命令。
- 不实现 group commit、后台 checkpoint、日志循环复用策略或完整 fsck。

## 验证

- Host 故障注入覆盖 commit 前失败、commit 后未安装、部分安装、清理失败、CRC 损坏、容量和 pin。
- 生产 QEMU 测试会向临时镜像注入“已提交、未安装”的事务，验证启动恢复、Shell 读取和日志头清理。
- 锁顺序遵循 `docs/LOCKING.md`。
