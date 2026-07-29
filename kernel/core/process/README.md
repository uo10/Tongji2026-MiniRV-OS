# kernel/core/process

- 模块负责人：A
- 当前状态：PCB、进程表、PID、基础状态机和资源所有权已实现
- 当前分支：`feat/a-process`

## 模块职责

- 维护固定容量的私有进程表和正数 PID 分配器。
- 定义 PCB、进程状态、父 PID、每进程内核栈和用户地址空间。
- 维护每个 hart 的当前进程绑定。
- 提供 RUNNABLE、RUNNING、SLEEPING 和 ZOMBIE 基础状态转换。
- 按睡眠通道实现无阻塞的 `process_wakeup`。
- 为后续调度器提供 A 私有的绑定、解绑和回收接口。

## 模块不负责什么

- 本分支不实现上下文切换或调度循环。
- 本分支不实现 `process_sleep`、`fork`、`exit`、`wait`。
- 本分支不创建首个用户进程，也不加载 ELF。
- 不定义或访问 `struct process_io` 的内部字段。
- 不实现文件描述符、inode、file 或文件类系统调用。

## 实现文件

- `process.c`：进程表、PID、PCB 资源、状态机和当前进程查询。
- `process_internal.h`：A 内部 PCB 与调度器交接接口。
- `tests/process_smoke.c`：4 hart 生命周期、迁移、容量和资源测试。
- `tests/run_process_tests.ps1`：符号、链接、QEMU 正反向测试。

## 已实现的公共接口

- `process_system_init`
- `process_current`
- `process_current_address_space`
- `process_current_io`
- `process_current_id`
- `process_wakeup`

公共声明保持在 `kernel/include/api/core/process.h`，本分支没有修改公共接口。

## 延后实现的公共接口

- `process_create_first_user`
- `process_sleep`
- `process_fork`
- `process_exit`
- `process_wait`

测试会确认这些符号没有固定返回值或其他占位实现。

## 资源所有权

- `process_allocate` 成功后，PCB 拥有一个物理页内核栈和一个新地址空间。
- 创建失败时已获得的资源全部回滚，进程槽恢复为 UNUSED。
- `process_abort` 仅释放 EMBRYO，`process_reap` 仅释放 ZOMBIE。
- 地址空间和内核栈在 PCB 锁外释放，释放期间槽位保持 REAPING。
- PCB 只保存不透明 `struct process_io *io`；当前阶段始终为 `NULL`。
- 将来接入 B 后，销毁 I/O 上下文必须在进程自旋锁外执行。

## 锁和并发约定

- 进程表锁保护槽位认领、PID 分配及父子关系建立/回收。
- 单个 PCB 锁保护状态、运行 hart、睡眠通道和资源字段。
- 同时需要两类锁时，顺序固定为进程表锁再到 PCB 锁。
- 当前进程绑定和解绑使用短暂的中断嵌套临界区。
- 任何地址空间释放、页释放或未来 I/O 销毁都不得持有 PCB 锁。
- `process_wakeup` 可以在中断路径调用，不睡眠，也不执行 I/O。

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
- 进程可从 hart 0 解绑并在 hart 1 重新绑定。
- 64 项进程表耗尽时返回空指针，回收后全部槽位可再次使用。
- 创建、终止和容量测试结束后物理空闲页数恢复。
- 未初始化使用、重复绑定、运行中回收和空睡眠通道必须 fail-stop。
- 生产 ELF 不包含 B 私有依赖或未解析符号。

## 后续工作

- `feat/a-scheduler` 添加 RISC-V 上下文保存、调度循环和 `scheduler_yield`。
- 调度器接入 `process_sleep`，并与 `process_wakeup` 完成真实阻塞/恢复。
- B 的 `process_io` 可用后实现 `fork`、`exit`、`wait` 的完整资源流程。
- 文件系统和用户运行时可用后创建首个用户进程并接入用户 Trap。
