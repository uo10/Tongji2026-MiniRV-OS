# kernel/core/process

- 模块负责人：A
- 当前状态：PCB、进程生命周期、系统收养者、`fork`、ELF `exec`、`kill`、首次用户进程及进程类系统调用注册已实现
- 当前分支：`feat/a-process-kill`

## 模块职责

- 维护固定容量的私有进程表和正数 PID 分配器。
- 定义 PCB、进程状态、父 PID、每进程内核栈和用户地址空间。
- 为用户进程保存不透明的 A 私有 Trap frame 页及准备状态。
- 维护每个 hart 的当前进程绑定。
- 提供 RUNNABLE、RUNNING、SLEEPING 和 ZOMBIE 基础状态转换。
- 按睡眠通道实现真实阻塞与无阻塞唤醒。
- 完成进程退出、父进程等待、退出状态复制和僵尸进程回收。
- 为用户进程维护终止标记，唤醒被杀死的睡眠进程，并在系统调用或 Trap 返回边界统一以 `-1` 退出。
- 将 PID 1 注册为系统收养者，在普通父进程退出时原子重挂接其存活或僵尸子进程。
- 以事务方式深复制用户地址空间、Trap frame 和不透明进程 I/O 上下文。
- 校验并加载 ELF64/RISC-V 可执行文件，建立带 guard page 的用户栈并事务式替换当前进程映像。
- 注册 `fork`、`exit`、`wait`、`exec` 和 `kill` 五个进程类系统调用处理函数。
- 按公共初始化顺序创建 PID 1，在可睡眠进程上下文完成文件系统后期初始化并加载 `/init`。
- 为调度器提供 A 私有的绑定、锁交接和回收接口。

## 模块不负责什么

- 不解析路径、inode 或文件内容；ELF 字节只通过 B 的公共 VFS 内核读取接口取得。
- 不定义或访问 `struct process_io` 的内部字段。
- 不实现文件描述符、inode、file 或文件类系统调用。

## 实现文件

- `process.c`：进程表、PID、PCB 资源、状态机、休眠、退出和等待。
- `fork.c`：用户地址空间、Trap frame 与进程 I/O 上下文的事务式复制。
- `exec.c`：ELF64 校验、`PT_LOAD` 映射、BSS 清零、参数栈和地址空间事务提交。
- `process_syscalls.c`：使用正式用户 ABI 编号注册五个进程类系统调用。
- `first_user.c`：创建 PID 1，引导 B 的后期存储初始化和 I/O 上下文，并事务式装入 `/init`。
- `exec_internal.h`：A 内部的 exec 处理函数与进程类系统调用注册入口。
- `process_internal.h`：A 内部 PCB 与调度器的原子锁交接接口。
- `tests/process_smoke.c`：4 hart 生命周期、迁移、容量和资源测试。
- `tests/run_process_tests.ps1`：符号、链接、QEMU 正反向测试。
- `tests/process_lifecycle_smoke.c`：父子等待、退出、用户状态复制和锁交接测试。
- `tests/run_process_lifecycle_tests.ps1`：生命周期符号、QEMU 正向、故障注入和 fail-stop 测试。
- `tests/process_reaper_smoke.c`：4 hart 孤儿重挂接、已有僵尸唤醒、PID 1 等待回收和资源恢复测试。
- `tests/run_process_reaper_tests.ps1`：系统收养者生产符号、正反向和注册/退出 fail-stop 测试。
- `tests/process_kill_program.S` 与 `tests/process_kill_smoke.c`：真实 U-mode 运行态、睡眠态、僵尸态和自杀语义测试。
- `tests/run_process_kill_tests.ps1`：生产符号、QEMU 正反向及无当前进程/持锁 fail-stop 测试。
- `tests/fork_smoke.c` 与 `tests/fork_program.S`：真实 U-mode 父子返回、寄存器、隔离和回收测试。
- `tests/fork_process_io_double.c`：只用于 A 测试的 B 公共接口替身，不进入生产镜像。
- `tests/run_fork_tests.ps1`：生产链接、QEMU 正反向、回滚和 fail-stop 测试。
- `tests/exec_program.S` 与 `tests/exec_smoke.c`：真实 U-mode exec、参数栈、映像替换、回滚和回收测试。
- `tests/exec_vfs_double.c`：只用于 A 测试的公共 VFS 接口替身，不进入生产镜像。
- `tests/run_exec_tests.ps1`：生产 VFS 链接、QEMU 正反向、OOM 回滚和 fail-stop 测试。
- `tests/first_user_program.S` 与 `tests/first_user_smoke.c`：真实 PID 1 `/init`、U-mode 参数、初始化回滚和多 hart 约束测试。
- `tests/first_user_storage_double.c`：只用于 A 回滚测试的 B 后期存储初始化接口替身，不进入生产镜像。
- `tests/run_first_user_tests.ps1`：生产 B 链接、QEMU 正反向、故障回滚和 fail-stop 测试。

## 已实现的公共接口

- `process_system_init`
- `process_current`
- `process_current_address_space`
- `process_current_io`
- `process_current_id`
- `process_sleep`
- `process_wakeup`
- `process_fork`
- `process_exit`
- `process_wait`
- `process_create_first_user`

公共声明保持在 `kernel/include/api/core/process.h`，本分支没有修改公共接口。

`process_exec_syscall` 与 `process_syscalls_register` 是 A 私有集成入口，不新增 A/B 公共契约。

## 资源所有权

- `process_allocate` 成功后，PCB 拥有一个物理页内核栈和一个新地址空间。
- 创建失败时已获得的资源全部回滚，进程槽恢复为 UNUSED。
- `process_abort` 仅释放 EMBRYO，`process_reap` 仅释放 ZOMBIE。
- `process_exit` 保存退出状态并进入 ZOMBIE，不释放当前内核栈或地址空间。
- 用户 Trap frame 由 Trap 模块建立、由 PCB 持有，并在地址空间销毁后单独释放。
- `process_wait` 成功复制退出状态后取得子进程回收责任；复制失败时保留 ZOMBIE 供调用方重试。
- 地址空间和内核栈在 PCB 锁外释放，释放期间槽位保持 REAPING。
- PCB 只保存不透明 `struct process_io *io` 和对应销毁回调，不访问 B 的私有字段。
- `fork` 依次取得子 PCB、内核栈、用户地址空间副本、I/O 上下文副本和 Trap frame；全部就绪后才发布为 RUNNABLE。
- `process_io_clone` 返回的引用一经交给 `process_adopt_io`，即由子 PCB 持有；后续任一步失败均由 `process_abort` 销毁。
- `process_exit` 在 PCB 锁内摘除 I/O 所有权，在不持有进程自旋锁时调用 `process_io_destroy`，随后才进入 ZOMBIE。
- `process_abort`、`process_reap` 和失败回滚同样在进程锁外销毁仍由 PCB 持有的 I/O 上下文。
- `exec` 先复制旧地址空间中的路径与参数，再打开 VFS 文件并完整构建新地址空间；任一步失败都关闭文件、销毁新空间并保留旧映像。
- 新 ELF 的可加载段和用户栈页由新地址空间拥有；trampoline 与现有 Trap frame 仅建立非拥有映射。
- `trap_exec_process` 成功提交后，PCB 取得新地址空间，调用方取得旧地址空间并在 PCB 锁外销毁。
- `exec` 不创建、复制或销毁 `process_io`，成功和失败都保留当前进程原有 I/O 上下文。
- 首进程先取得新 `process_io` 和完整用户映像，全部就绪后才把二者提交给 PID 1；提交前失败必须销毁 I/O、关闭 VFS 文件并回收全部新页。
- 首进程提交成功后 PCB 拥有新的地址空间、Trap frame 和 `process_io`，旧的空地址空间在 PCB 锁外销毁。
- PID 1 的 PCB 在注册为系统收养者后保持常驻，不允许通过 `process_abort`、`process_exit` 或 `process_reap` 销毁。
- 普通进程退出时，其直接子进程的父 PID 在进入 ZOMBIE 前统一改为 PID 1；子进程原有 PCB、地址空间和 I/O 所有权不变。
- 已经是 ZOMBIE 的孤儿由 PID 1 的 `process_wait` 取得回收责任，仍存活的孤儿在后续退出时直接唤醒 PID 1。

## 锁和并发约定

- 进程表锁保护槽位认领、PID 分配及父子关系建立/回收。
- 单个 PCB 锁保护状态、运行 hart、睡眠通道和资源字段。
- 同时需要两类锁时，顺序固定为进程表锁再到 PCB 锁。
- 等待锁串行化子进程退出可见性、父进程扫描、孤儿重挂接和入睡交接。
- 孤儿重挂接始终按“等待锁，再到单个 PCB 锁”的顺序逐项更新，不同时持有两个 PCB 锁。
- `process_sleep` 要求调用方恰好持有一个自旋锁；它在持有 PCB 锁后释放该锁，恢复执行前重新取得原锁。
- `process_exit` 和 `process_wait` 的公开入口要求调用方不持有自旋锁且中断禁用深度为零。
- `process_fork` 也要求无自旋锁、无中断禁用嵌套；调用 B 的克隆和销毁接口时不持有 PCB 锁。
- `process_exec_syscall` 同样要求无自旋锁、无中断禁用嵌套；VFS I/O、页分配和地址空间销毁期间不持有 PCB 锁。
- `process_create_first_user` 只能由 hart 0 在无当前进程、无自旋锁和无中断禁用嵌套时调用一次；可能睡眠的后期文件系统初始化在 PID 1 的调度上下文内执行。
- 系统收养者注册是 A 私有的一次性操作，只接受 hart 0 创建的 EMBRYO 状态 PID 1；非法、重复或持锁注册进入 fail-stop。
- 当前进程绑定和解绑使用短暂的中断嵌套临界区。
- 任何地址空间释放、页释放或未来 I/O 销毁都不得持有 PCB 锁。
- `process_wakeup` 可以在中断路径调用，不睡眠，也不执行 I/O。
- `process_kill` 只在无自旋锁、无中断禁用嵌套的当前进程上下文调用；它仅短暂持有目标 PCB 锁，不睡眠也不执行 I/O。
- 杀死 SLEEPING 进程与其入睡交接由同一 PCB 锁串行化：无论终止标记先写入还是 SLEEPING 状态先发布，目标最终都保持 RUNNABLE，不会丢失唤醒。

## 返回与错误语义

- `process_sleep` 被唤醒后返回，且返回时重新持有调用方传入的锁。
- `process_exit` 不返回。
- `process_fork` 在父进程返回正数子 PID，在子进程返回 0；资源不足返回 `MINIRV_ENOMEM`，调用上下文不完整返回 `MINIRV_EINVAL`。
- `exec` 成功后不返回旧映像，新程序入口取得 `a0=argc`、`a1=argv`；失败返回负错误码并从旧映像继续执行。
- `process_create_first_user` 成功发布 PID 1 后返回；重复调用、错误 hart、进程上下文调用或持锁调用进入 fail-stop，PID 1 的后续初始化失败同样 fail-stop。
- 已注册的 PID 1 调用 `process_exit` 会进入 fail-stop，不允许系统失去孤儿回收者。
- 非法 ELF、段重叠、零页映射、非法入口、相对路径和参数超限返回 `MINIRV_EINVAL`；用户指针错误返回 `MINIRV_EFAULT`，短读或 VFS I/O 错误返回 `MINIRV_EIO`。
- `process_wait(0)` 回收任一 ZOMBIE 子进程并返回其正数 PID。
- 非零状态地址必须是当前地址空间内可写的用户地址；复制失败返回 `MINIRV_EFAULT`。
- 没有子进程时返回 `MINIRV_ENOENT`。
- `kill` 的 PID 小于等于零时返回 `MINIRV_EINVAL`，PID 1 返回 `MINIRV_EBUSY`，不存在、已退出或非用户目标返回 `MINIRV_ENOENT`。
- 成功 `kill` 返回 `MINIRV_OK`；目标在下一次用户 Trap 返回边界退出，睡眠目标先被唤醒，退出状态统一为 `-1`。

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
- 父子在真实 U-mode 从同一条 `ecall` 后续指令继续，父进程取得 PID、子进程取得 0，通用寄存器和栈保持。
- 父子用户页必须是独立物理副本，写入互不影响；子进程系统调用上下文必须为空闲状态。
- I/O 克隆失败和 Trap frame 分配失败必须完整回滚 PCB、地址空间、I/O 引用和物理页。
- ELF 头、程序头、段范围、权限、重叠、入口和保留地址必须经过校验；`p_memsz-p_filesz` 必须清零。
- 成功 exec 后旧用户页全部回收，通用寄存器清零，参数顺序、空终止项、16 字节栈对齐和 guard page 均符合 ABI。
- ELF 短读、VFS 读错、无效参数和内存耗尽必须关闭文件并完整保留旧地址空间、旧数据及 `process_io`。
- 未持锁休眠、空通道、持锁 wait/exit/fork、无当前进程 fork 和所有权不匹配必须 fail-stop；未注册系统收养者时带活动子进程退出也必须 fail-stop。
- 无当前进程或持有自旋锁调用 exec 必须 fail-stop。
- PID 1 必须且只能创建一次，以 `argc=1`、`argv={"init", NULL}` 进入 `/init`，且保留 ELF 页权限、guard page 和 16 字节栈对齐。
- 普通父进程退出时，存活子进程和已有 ZOMBIE 子进程必须原子重挂接到 PID 1；PID 1 必须被唤醒并取得最终回收责任。
- 多代进程全部回收后，除常驻 PID 1 外的 PCB 和物理页必须恢复到建立子树前的基线。
- PID 1 退出、重复注册、非 PID 1 注册和持锁注册系统收养者必须 fail-stop。
- 后期文件系统初始化、I/O 上下文创建、VFS 读取和内存分配失败必须保持空 PID 1 地址空间并回收所有临时资源。
- 重复创建、非 hart 0、已有当前进程或持有自旋锁调用首次用户进程入口必须 fail-stop。
- 集成生产 ELF 必须链接真实 B 对象，不包含未解析符号，也不得从 A 源码包含 B 私有头文件。
- `kill` 必须覆盖运行、睡眠、已退出和自杀路径；被杀进程不得再次执行用户指令，全部回收后 PCB 与物理页恢复基线。
- 无当前进程或持有自旋锁调用 A 私有终止入口必须 fail-stop，故障注入镜像必须由反向测试识别为失败。

## 后续工作

- 待外部中断与 B 的设备中断分发公共契约就绪后，进行 `/init -> /sh` 端到端交互验收。
