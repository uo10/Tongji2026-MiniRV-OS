# kernel/core/scheduler

- 模块负责人：A
- 当前状态：调度器、RV64 内核上下文切换与用户态时钟抢占已实现
- 当前分支：`feat/a-preemption`

## 模块职责

- 初始化每个 hart 的私有调度状态。
- 从进程表中以轮转游标选择 `RUNNABLE` 进程。
- 原子完成 `RUNNABLE -> RUNNING` 的进程认领。
- 保存和恢复 `ra`、`sp` 与 `s0` 至 `s11`。
- 支持进程主动让出 CPU。
- 支持时钟中断将正在运行的用户进程从 `RUNNING` 转回 `RUNNABLE`。
- 支持被抢占进程在原 hart 或其他 hart 恢复用户态执行。
- 支持进程持锁进入睡眠，并在恢复后重新取得原锁。
- 支持退出进程以 ZOMBIE 状态完成不返回的上下文切换。
- 支持进程在不同 hart 之间恢复执行。
- 支持通过 A 私有挂钩暂停、恢复和丢弃附着在执行流上的系统调用上下文。
- 调度切换前后保持 hart 自己的全局中断状态，避免进程状态泄漏到调度循环。
- 在进程返回调度器前保持 PCB 锁，防止两个 hart 同时使用同一内核栈。
- 没有可运行进程时通过 `wfi` 等待事件。

## 模块不负责什么

- 不实现 `fork`、`exit`、`wait` 或父子进程回收策略。
- 不实现第一个用户进程和用户态上下文。
- 不实现任意内核态抢占；内核态时钟 Trap 只负责 tick 记账。
- 不实现文件系统阻塞 I/O、文件描述符或设备轮询。
- 不访问 `kernel/io`、`user` 或 `mkfs` 私有文件。

## 主要实现

- `context.h`：RV64 被调用者保存寄存器上下文布局。
- `context_switch.S`：真实的 RV64 内核上下文切换。
- `scheduler.c`：每 hart 调度状态、轮转选择、主动让出、用户态抢占和结束当前执行上下文。
- `scheduler_internal.h`：A 私有的进程准备、单步调度和测试观测接口。

## 对外提供哪些接口

- `scheduler_system_init`
- `scheduler_run`
- `scheduler_yield`

公共声明保持在 `kernel/include/api/core/scheduler.h`，本模块没有修改公共接口。

## A 私有协作接口

- `scheduler_prepare_process` 在进程进入 `RUNNABLE` 前建立首个内核上下文。
- `scheduler_run_once` 执行一个可测试的调度周期。
- `scheduler_register_context_hooks` 注册用户 Trap 的系统调用上下文迁移挂钩。
- `scheduler_preempt_current` 在用户时钟 Trap 中执行不附带系统调用上下文的抢占交接。
- `scheduler_preemption_count` 提供每 hart 抢占计数，仅供 A 的测试观测使用。
- `scheduler_sleep_current` 执行外部锁到 PCB 锁的原子交接，并在恢复后重新取得外部锁。
- `scheduler_finish_current` 将当前执行上下文交还调度器并进入 `ZOMBIE`。
- `scheduler_finish_current_locked` 在持有进程等待锁时完成退出交接并唤醒父进程。
- `process_scheduler_claim_next` 在持有 PCB 锁的状态下认领可运行进程。
- `process_scheduler_depart_current` 在切换前清除当前 hart 的进程绑定。
- `process_scheduler_depart_current_releasing_lock` 在状态转换完成后释放调用方锁，同时保留 PCB 锁。

这些接口只允许 A 的进程、调度与后续用户进程启动代码使用，不属于 A/B 公共契约。

## 上下文与锁约定

1. 调度器认领进程时获得 PCB 锁，将状态改为 `RUNNING`，然后保持该锁完成上下文切换。
2. 新进程入口或恢复后的 `scheduler_yield` 负责释放调度器交接的 PCB 锁。
3. 进程让出时必须没有持有其他自旋锁，且中断禁用嵌套深度必须为零。
4. 进程让出前重新获得 PCB 锁、清除当前 hart 绑定并改变状态，再切回该 hart 的调度上下文。
5. 调度器恢复后释放 PCB 锁；此后其他 hart 才能认领该进程。
6. `tp` 不进入进程上下文，始终表示当前物理 hart，因此进程可以安全迁移。
7. 调度器保存进入进程前的 hart 中断状态，并在进程交回 CPU 后恢复该状态。
8. 休眠入口要求恰好持有一个外部自旋锁；先获得 PCB 锁并标记 SLEEPING，再释放外部锁，避免检查条件与入睡之间丢失唤醒。
9. 睡眠进程恢复时先释放调度器交接的 PCB 锁，再重新取得外部锁，最后返回调用方。
10. 退出路径使用同样的锁交接进入 ZOMBIE；它不会恢复到退出进程，也不会提前释放其内核栈。
11. 进程让出或睡眠前暂停当前系统调用上下文，恢复执行后按当前 hart 重新绑定；退出时直接丢弃上下文。
12. 用户态抢占入口要求硬件中断已关闭、未持有自旋锁且中断禁用嵌套深度为零；违反任一条件必须 fail-stop。
13. 活动系统调用上下文不得走时钟抢占入口；系统调用期间发生的内核态时钟 Trap 只记账，不切换执行流。
14. 被抢占进程恢复到用户 Trap 返回路径前必须再次保持硬件中断关闭，随后由 `sret` 恢复用户中断状态。

## 依赖 B 的哪些接口

- 无。
- 后续由 B 发起的阻塞 I/O 必须通过 A 的 `process_sleep`/`process_wakeup` 契约进入调度器，不能直接操作调度状态。

## 测试

```powershell
make -C boot test-scheduler
make -C boot test-process-lifecycle
make -C boot test-preemption
```

正向测试验证：

- `scheduler_run_once` 的空队列行为。
- 4 hart 并发调度及同一进程排他运行。
- 主动让出后继续执行。
- 进程从 hart 0 迁移到 hart 1。
- 用户 `ecall` 处理函数让出后可跨 hart 恢复并继续读取原参数。
- `ra`、`sp` 与 `s0` 至 `s11` 跨迁移保持。
- 进程改变中断位后让出不会污染旧 hart 或新 hart 的调度状态。
- 进程结束后进入 `ZOMBIE` 并可回收。
- 父进程等待与子进程退出之间不会丢失唤醒。
- 睡眠进程恢复时重新持有调用方锁。
- 所有内核栈和地址空间资源完整归还。
- 4 个无主动让出的 U-mode CPU 密集进程占满 4 个 hart 时，第 5 个控制进程只能依靠时钟抢占获得 CPU。
- 被抢占进程跨 hart 恢复后，Trap frame、用户页表和用户寄存器保持不变。
- 用户态抢占计数递增，而仅在内核态处理时钟不会产生抢占计数。

反向测试验证：

- 未初始化使用必须失败停止。
- 未准备上下文的 `RUNNABLE` 进程不得执行。
- 没有当前进程时不得让出。
- 持有其他自旋锁时不得让出。
- 进程入口意外返回必须失败停止。
- 没有当前进程、硬件中断仍开启或附着系统调用上下文时不得执行抢占交接。
- 关闭用户时钟后，CPU 密集进程必须使控制进程保持饥饿，证明正向用例不是依靠主动让出通过。

## 验收标准

- 生产镜像包含全部调度器公共符号且不存在未解析符号。
- QEMU 4-hart 正向测试退出码为 0。
- 用户态抢占正向镜像必须通过多轮 4-hart 压力复跑。
- 故障注入镜像必须以非零状态退出。
- 所有非法状态测试都必须稳定停机而不是继续运行。
- 既有 boot、memory、vm、sync、interrupt、trap、syscall 和 process 测试保持通过。
- 不依赖宿主 libc，不包含 B 私有头文件，不提供固定返回值假实现。
