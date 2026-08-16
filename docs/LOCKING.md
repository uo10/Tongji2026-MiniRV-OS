# 锁和并发约定

## 锁类型

- 自旋锁由 A 实现，适合短临界区，不得在持有自旋锁时睡眠。
- 睡眠锁由 A 实现，适合可能阻塞的 I/O 或长时间临界区。
- 锁对象存储布局定义在 `kernel/include/api/core/sync.h`，调用方可以嵌入锁对象。
- B 可以使用 A 的锁接口，但不得读取、修改或依赖锁结构内部字段。

## 通用规则

- 持有自旋锁时不得调用可能睡眠的接口。
- 持有进程自旋锁时不得调用 `process_io_destroy`。
- 文件系统、缓冲区缓存和控制台等待事件时，必须使用 `process_sleep` 和 `process_wakeup`。
- `process_sleep(channel, lock)` 的调用方必须按约定持有传入的自旋锁。
- 任何跨模块锁顺序变更必须先更新本文件和 `docs/INTERFACES.md`。

## 建议锁顺序

初始建议锁顺序如下，后续实现可以细化，但不得形成反向等待：

```text
进程状态锁
        ↓
process_io 锁
        ↓
file 引用锁
        ↓
文件系统 journal 睡眠锁
        ↓
file I/O 睡眠锁 / 文件系统 namespace 睡眠锁
        ↓
inode 锁
        ↓
buffer cache 锁
        ↓
块设备队列锁
```

- `process_io` 锁内只摘取或安装引用，不执行文件关闭、磁盘 I/O 或用户复制。
- file 引用锁只保护引用计数和槽位状态，不得跨睡眠持有。
- journal 睡眠锁串行化写事务；事务入口必须在获取 file I/O、namespace 或 inode 锁前获取它。
- file I/O 睡眠锁保护共享顺序偏移；`vfs_read_at` 不使用顺序偏移。
- namespace 睡眠锁串行化路径查找后的创建、删除和链接数修改；持久化原子性由 journal 提供。
- journal commit 在持有 journal 锁时按 `payload → commit header → home blocks → clear header` 顺序执行块 I/O。

## 用户复制

- usercopy 接口本身不执行磁盘 I/O。
- 调用 usercopy 时，内核缓冲区必须在整个复制期间保持有效。
- B 不得为了图省事直接把用户地址传给文件系统或块设备内部函数。

## 中断上下文

- 中断上下文不得调用可能睡眠的接口。
- UART 和块设备的中断处理逻辑由 B 实现，但分发和中断基础由 A 管理。
- 中断处理只做必要唤醒和状态记录，复杂 I/O 后续放到可睡眠上下文。
