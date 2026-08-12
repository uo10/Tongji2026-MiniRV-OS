# kernel/core/trap

- 模块负责人：A
- 当前状态：内核/用户 Trap、系统调用交接、时钟抢占、UART 外部中断分发、fork/exec 与进程终止已实现
- 当前分支：`feat/a-system-integration`

## 模块职责

- 保存和恢复内核态与用户态通用寄存器。
- 记录 `scause`、`sepc`、`stval` 和 `sstatus`。
- 分发 Supervisor 软件中断、外部中断和用户 `ecall`。
- 将来自 U-mode 的 Supervisor 时钟中断交给调度器执行抢占。
- 在内核页表与用户页表之间安全切换。
- 校验用户入口、用户栈、trampoline 和 Trap frame 映射后执行 `sret`。

## 模块不负责什么

- 不实现具体文件类系统调用。
- 不实现进程创建、`fork`、ELF 加载或用户程序运行时。
- 不实现 UART、块设备或文件系统逻辑。
- 不访问 B 的私有结构或私有处理函数。

## 实现方式

- `kernel_trap_vector` 在当前内核栈保存并恢复全部通用寄存器。
- `user_trap_vector` 位于独立的一页 trampoline 中，用户页表和内核页表都以固定虚拟地址映射同一物理页。
- 每个已准备的用户进程拥有一个独立物理页 Trap frame；用户页表以 Supervisor-only 权限映射该页。
- 用户 Trap 入口先在用户页表下保存寄存器，再恢复内核 `sp`、`tp`、`gp` 并切换到内核 `satp`。
- 用户返回先设置用户 `sepc`、`sstatus` 和 `stvec`，在 trampoline 中切换到用户 `satp`，恢复寄存器后执行 `sret`。
- 用户 `ecall` 将 `a0` 至 `a5` 和 `a7` 交给系统调用核心，返回值写回用户 `a0`，`sepc` 前进 4 字节。
- 用户时钟 Trap 先完成 tick 记账，再调用调度器保存内核返回路径并将进程改回 `RUNNABLE`；恢复后继续使用原 Trap frame 返回用户态。
- `fork` 为子进程建立独立 Trap frame，复制用户寄存器和返回 PC，将子进程 `a0` 设为 0，并清空内核返回字段与活动系统调用状态。
- `exec` 复用当前 Trap frame，将其以非拥有方式映射到新地址空间；提交时切换 PCB 和系统调用上下文的地址空间，并重置新程序寄存器与入口。
- PID 1 在内核调度上下文构建完整 `/init` 映像后新建 Trap frame，一次提交地址空间、用户寄存器和首次返回状态。
- 每次用户态返回前检查当前进程终止标记；被杀进程直接进入统一退出路径，不再执行下一条用户指令。
- 内核态时钟 Trap 只完成 tick 记账，不在任意内核临界区触发调度。
- 外部中断先 claim PLIC source，再交给 interrupt 模块的注册表分发，最后 complete 同一个 source。
- 未注册的外部中断 source 在 complete 后进入 fail-stop，避免 PLIC 源保持未完成状态。
- 未知内核异常、用户非法指令、错误映射和非法调用上下文均进入关闭中断的 fail-stop。

## 已实现的公共接口

- `trap_system_init`
- `trap_cpu_init`
- `trap_handle_kernel`
- `trap_handle_user`
- `trap_return_to_user`

## A 私有协作接口

- `trap_user_system_init` 验证 trampoline 并注册调度上下文挂钩。
- `trap_prepare_process` 为 EMBRYO 进程安装 trampoline、Trap frame、用户入口和用户栈。
- `trap_clone_process` 校验父进程上下文，为 EMBRYO 子进程安装 trampoline 并复制独立 Trap frame。
- `trap_exec_process` 校验当前 RUNNING 进程和活动系统调用上下文，安装保留映射并原子提交新地址空间。
- `trap_prepare_current_process` 为当前尚未进入用户态的 RUNNING 进程安装首个 Trap frame，并原子接管已构建的用户地址空间。
- `trap_enter_user_process` 是新建或克隆用户进程首次被调度时的统一、不可返回入口。
- `trap_capture_current` 提供每 hart Trap 记录。
- `trap_dispatch_supervisor_interrupt` 复用内核态和用户态中断分发。

这些接口只允许 A 的启动、进程、VM、调度器和测试代码使用，不属于 A/B 公共契约。

## 资源与并发约定

- Trap frame 由 PCB 持有，在地址空间销毁后、内核栈释放前回收。
- trampoline 映射不转移内核文本页所有权；Trap frame 映射也不重复取得物理页所有权。
- `trap_prepare_process` 只接受尚未建立调度上下文的 EMBRYO 进程，重复准备返回 `MINIRV_EBUSY`。
- `trap_clone_process` 只接受当前 RUNNING 父进程和未准备的 EMBRYO 子进程；映射失败会撤销已建立的 trampoline 映射并释放 Trap frame。
- `trap_exec_process` 在提交前失败会撤销新空间中的保留映射；提交后将旧地址空间所有权返回给进程模块，并保持 Trap frame 由 PCB 单独拥有。
- `trap_prepare_current_process` 在提交前失败同样撤销保留映射并释放新 Trap frame；提交后把原空地址空间所有权交回进程模块销毁。
- `trap_return_to_user` 要求存在当前进程、未持有自旋锁且中断嵌套深度为零。
- 用户 Trap 初始阶段保持中断关闭；仅在系统调用处理函数执行期间允许内核中断。
- 系统调用中的 `yield`、睡眠和退出由调度器挂钩暂停、恢复或丢弃当前 Trap frame 内的系统调用上下文。
- 用户时钟抢占发生在系统调用分发之外，入口保持中断关闭且不得附着活动系统调用上下文。
- 终止标记检查发生在未持锁且中断嵌套深度为零的返回边界；退出路径负责丢弃可能附着的系统调用上下文。

## 依赖 B 的哪些接口

- 文件类系统调用由 B 注册到 A 的系统调用核心，用户 Trap 不直接调用 B 的私有处理函数。
- 当前用户 Trap 基础不依赖任何 B 私有实现。
- UART 设备处理器经 B 的公共 `uart_handle_interrupt` 注册；Trap 不包含 B 私有头文件。

## 测试与验收标准

- 4 hart 必须通过生产向量进入真实 U-mode，并完成 `ecall` 和返回。
- 用户寄存器、用户 `gp`、用户 `tp` 和返回地址在 Trap 前后必须保持。
- 执行中的系统调用必须能从 hart 0 切出并在 hart 1 恢复。
- 未知系统调用返回 `MINIRV_ENOSYS`，已注册调用正确读取参数和回写结果。
- 没有当前进程、未准备进程、不可执行返回地址和用户非法指令必须 fail-stop。
- 用户映射不得覆盖保留的 Trap frame 和 trampoline 页面。
- 进程回收后 Trap frame、用户页和页表不得泄漏。
- `fork` 后父子必须从同一用户 PC 继续，只有 `a0` 返回值不同；子 Trap frame 不得继承活动系统调用归属。
- `exec` 后必须从新 ELF 入口执行，除 `a0=argc`、`a1=argv` 和新栈指针外不继承旧用户寄存器。
- PID 1 首次进入 `/init` 时必须拥有独立 Trap frame，除 `a0=1`、`a1=argv` 和用户栈外通用用户寄存器均为零。
- 运行中的用户进程被标记终止后，必须在下一次时钟或系统调用 Trap 返回前退出；自杀系统调用不得返回用户态。
- 生产 ELF 必须包含用户 Trap 符号且不存在未解析符号。
- 既有 A 模块和公共头文件检查不得回归。

运行：

```powershell
make -C boot test-trap
make -C boot test-user-trap
make -C boot test-preemption
make -C boot test-fork
make -C boot test-exec
make -C boot test-first-user
make -C boot test-process-kill
```
