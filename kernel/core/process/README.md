# kernel/core/process

- 模块负责人：A
- 当前状态：PCB、调度阻塞、退出、等待、用户 Trap frame 所有权与资源回收已实现
- 最近扩展分支：`feat/a-user-trap`

## 模块职责

- 维护固定容量的私有进程表和正数 PID 分配器。
- 定义 PCB、进程状态、父 PID、每进程内核栈和用户地址空间。
- 为用户进程保存不透明的 A 私有 Trap frame 页及准备状态。
- 维护每个 hart 的当前进程绑定。
- 提供 RUNNABLE、RUNNING、SLEEPING 和 ZOMBIE 基础状态转换。
- 按睡眠通道实现真实阻塞与无阻塞唤醒。
- 完成进程退出、父进程等待、退出状态复制和僵尸进程回收。
- 为调度器提供 A 私有的绑定、锁交接和回收接口。

## 模块不负责什么

- 不实现 `fork`、第一个用户进程或 ELF 加载。
- 当前不接管非空 `process_io`，也不实现孤儿进程托管。
- 不定义或访问 `struct process_io` 的内部字段。
- 不实现文件描述符、inode、file 或文件类系统调用。

## 实现文件

- `process.c`：进程表、PID、PCB 资源、状态机、休眠、退出和等待。
- `process_internal.h`：A 内部 PCB 与调度器的原子锁交接接口。
- `tests/process_smoke.c`：4 hart 生命周期、迁移、容量和资源测试。
- `tests/run_process_tests.ps1`：符号、链接、QEMU 正反向测试。
- `tests/process_lifecycle_smoke.c`：父子等待、退出、用户状态复制和锁交接测试。
- `tests/run_process_lifecycle_tests.ps1`：生命周期符号、QEMU 正向、故障注入和 fail-stop 测试。

## 已实现的公共接口

- `process_system_init`
- `process_current`
- `process_current_address_space`
- `process_current_io`
- `process_current_id`
- `process_sleep`
- `process_wakeup`
- `process_exit`
- `process_wait`

公共声明保持在 `kernel/include/api/core/process.h`，本分支没有修改公共接口。

## 延后实现的公共接口

- `process_create_first_user`
- `process_fork`

测试会确认这些延后符号没有固定返回值或其他占位实现。

## 资源所有权

- `process_allocate` 成功后，PCB 拥有一个物理页内核栈和一个新地址空间。
- 创建失败时已获得的资源全部回滚，进程槽恢复为 UNUSED。
- `process_abort` 仅释放 EMBRYO，`process_reap` 仅释放 ZOMBIE。
- `process_exit` 保存退出状态并进入 ZOMBIE，不释放当前内核栈或地址空间。
- 用户 Trap frame 由 Trap 模块建立、由 PCB 持有，并在地址空间销毁后单独释放。
- `process_wait` 成功复制退出状态后取得子进程回收责任；复制失败时保留 ZOMBIE 供调用方重试。
- 地址空间和内核栈在 PCB 锁外释放，释放期间槽位保持 REAPING。
- PCB 只保存不透明 `struct process_io *io`；本分支只允许其为 `NULL`。
- B 的 `process_io_destroy` 接入前，携带非空 I/O 上下文退出会 fail-stop，避免静默泄漏引用。
- 孤儿进程托管接入前，仍有子进程的进程不得退出。

## 锁和并发约定

- 进程表锁保护槽位认领、PID 分配及父子关系建立/回收。
- 单个 PCB 锁保护状态、运行 hart、睡眠通道和资源字段。
- 同时需要两类锁时，顺序固定为进程表锁再到 PCB 锁。
- 等待锁串行化子进程退出可见性、父进程扫描和入睡交接。
- `process_sleep` 要求调用方恰好持有一个自旋锁；它在持有 PCB 锁后释放该锁，恢复执行前重新取得原锁。
- `process_exit` 和 `process_wait` 的公开入口要求调用方不持有自旋锁且中断禁用深度为零。
- 当前进程绑定和解绑使用短暂的中断嵌套临界区。
- 任何地址空间释放、页释放或未来 I/O 销毁都不得持有 PCB 锁。
- `process_wakeup` 可以在中断路径调用，不睡眠，也不执行 I/O。

## 返回与错误语义

- `process_sleep` 被唤醒后返回，且返回时重新持有调用方传入的锁。
- `process_exit` 不返回。
- `process_wait(0)` 回收任一 ZOMBIE 子进程并返回其正数 PID。
- 非零状态地址必须是当前地址空间内可写的用户地址；复制失败返回 `MINIRV_EFAULT`。
- 没有子进程时返回 `MINIRV_ENOENT`。

## 状态机

```text
UNUSED -> ALLOCATING -> EMBRYO -> RUNNABLE
                                 -> RUNNING
RUNNING -> RUNNABLE
RUNNING -> SLEEPING -> RUNNABLE
RUNNING -> ZOMBIE -> REAPING -> UNUSED
EMBRYO  -> REAPING -> UNUSED
```

非法转换、重复绑定和运行中回收会进入 fail-stop。

## 测试与验收标准

- 4 hart 并发分配得到不同 PCB、PID、内核栈和地址空间。
- 当前进程、PID、地址空间和不透明 I/O 查询符合约定。
- 多进程可按共享通道睡眠并由一次 wakeup 转为 RUNNABLE。
- 父进程可以无丢失唤醒地等待子进程退出，并取得 PID 与退出状态。
- 无效用户状态地址返回 `MINIRV_EFAULT`，且随后可使用有效地址重试。
- `process_sleep` 被唤醒后重新持有原自旋锁。
- 进程可从 hart 0 解绑并在 hart 1 重新绑定。
- 64 项进程表耗尽时返回空指针，回收后全部槽位可再次使用。
- 创建、终止和容量测试结束后物理空闲页数恢复。
- 未持锁休眠、空通道、持锁 wait/exit、非空 I/O 上下文退出和带活动子进程退出必须 fail-stop。
- 生产 ELF 不包含 B 私有依赖或未解析符号。

## 后续工作

- B 的 `process_io` 可用后，在 PCB 锁外接入创建、复制和销毁流程。
- `process_create_first_user` 可用后建立系统回收者，并为退出进程实现子进程重新托管。
- A 的用户地址空间深复制已由 `address_space_clone_user` 提供；待 B 的 `process_io_clone` 合入 A/B 集成基线后实现 `process_fork`。
- 文件系统和用户运行时可用后加载 ELF，并通过已完成的用户 Trap 路径创建首个用户进程。
