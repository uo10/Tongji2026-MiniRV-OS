# boot

- 模块负责人：A
- 当前状态：启动、A/B 初始化编排、内核日志、PID 1、UART 外部中断与真实 Shell 输入链路已实现
- 当前扩展分支：`feat/a-system-integration`

## 模块职责

- 提供 RISC-V 内核入口的启动骨架。
- 建立启动栈，完成 BSS 清零。
- 完成 Machine Mode 初始化以及到 Supervisor Mode 的切换。
- 配置启动阶段所需 CSR。
- 维护内核链接脚本与内核主初始化流程。

## 模块不负责什么

- 不实现 UART、控制台、块设备、文件系统或用户程序。
- 不实现进程 I/O 上下文和文件描述符表。
- 不绕过公共接口直接访问 B 的私有模块。

## 实现文件

- `entry.S`：内核入口、启动栈、BSS 清零、多 hart 屏障和 M Mode 初始化。
- `linker.ld`：QEMU virt 上从 `0x80000000` 加载的 RV64 ELF 布局。
- `kernel_main.c`：进入 S Mode 后的 A/B 公共初始化编排、首次用户进程创建和 hart 在线状态。
- `observability.c`：只读启动阶段和真实系统计数事件，不参与启动、Trap 或调度控制。
- `include/boot_config.h`：A 私有的启动地址、栈大小和 hart 数量配置。
- `Makefile`：A 模块测试入口，并将 A 核心对象与 B 的生产对象链接为统一内核镜像。
- `../kernel/core/klog/klog.c`：在 UART 早期初始化后提供启动日志、级别过滤和 panic 诊断。

## 对外提供哪些接口

- `_start` 是内核 ELF 入口，不是 C 公共 API。
- `kernel_main(hart_id, device_tree_address)` 是启动汇编到后续内核主流程的 A 私有交接点。
- 本模块不新增或修改 `kernel/include/api` 下的公共接口。

## 依赖 B 的哪些接口

- `uart_init_early`
- `console_system_init`
- `block_device_system_init`
- `buffer_cache_system_init`
- `filesystem_init_early`
- `file_syscalls_register`

## 当前启动流程

1. QEMU virt 以 `-bios none` 从 `0x80000000` 进入 `_start`。
2. 每个受支持的 hart 获得独立的 4 KiB 启动栈。
3. hart 0 清零 BSS，其他 hart 等待清零屏障。
4. 启动代码配置委托、PMP、计数器权限、机器时钟、`satp`、`mstatus` 与 `mepc`。
5. `mret` 进入 S Mode，关闭 S Mode 中断并安装早期 Trap 停机入口。
6. 所有 hart 调用 `kernel_main` 并初始化各自的中断嵌套状态。
7. hart 0 先调用 `uart_init_early` 和 `klog_system_init`，输出启动信息，再初始化物理页分配器、Sv39 内核页表和 PLIC，并把公共 `uart_handle_interrupt` 注册到 UART source 10。
8. hart 0 注册 `fork/exit/wait/exec/kill`，初始化用户 Trap，再依次调用控制台、块设备、缓冲区、文件系统早期初始化和文件类系统调用注册。
9. hart 0 调用 `process_create_first_user` 发布 PID 1；PID 1 首次被调度后在可睡眠上下文调用 `filesystem_init_late`，取得 B 的 I/O 上下文并加载 `/init`。
10. 其他 hart 等待全局状态就绪，随后各自写入 `satp`、刷新 TLB 并初始化 PLIC context。
11. 每个 hart 安装内核 Trap 向量，再启用 Supervisor 时钟和全局 S 中断。
12. hart 0 启用 PLIC UART source 10 与 Supervisor 外部中断。
13. 所有 hart 记录启动状态并进入各自的调度循环；没有可运行进程时通过 `wfi` 等待时钟或设备事件。

## 构建与测试

需要 GNU Make、`riscv-none-elf-gcc` 工具链和 `qemu-system-riscv64`。工具不在 `PATH` 时，可以通过 `TOOLCHAIN_PREFIX` 与 `QEMU` 覆盖完整路径。

```powershell
make -C boot
make -C boot test
make -C boot test-boot
make -C boot test-memory
make -C boot test-vm
make -C boot test-vm-clone
make -C boot test-sync
make -C boot test-sleeplock
make -C boot test-interrupt
make -C boot test-klog
make -C boot test-trap
make -C boot test-user-trap
make -C boot test-syscall
make -C boot test-process
make -C boot test-process-lifecycle
make -C boot test-process-reaper
make -C boot test-process-kill
make -C boot test-scheduler
make -C boot test-preemption
make -C boot test-fork
make -C boot test-exec
make -C boot test-first-user
make -C boot test-system-integration FS_IMAGE=../fs.img
```

例如：

```powershell
make -C boot test `
  TOOLCHAIN_PREFIX=D:/tools/riscv/bin/riscv-none-elf- `
  QEMU=D:/tools/qemu/bin/qemu-system-riscv64.exe
```

`test` 会运行当前全部 A 模块测试；各模块也可以通过对应的 `test-*` 目标单独运行。启动测试会检查 ELF64/RISC-V 类型、入口地址、关键符号和未解析符号，并在 QEMU 中以 4 hart 验证 BSS 清零、独立栈、设备树地址、`satp` 与中断状态。内核日志测试通过真实 UART 串口验证格式化、级别过滤、多 hart 行完整性和 panic fail-stop；VM 克隆测试验证稀疏用户映射的独立物理副本、权限保持、4-hart 并发克隆、保留页排除、MMIO 拒绝和内存耗尽回滚；同步测试验证自旋锁竞争和中断嵌套；睡眠锁测试验证进程真实阻塞、唤醒、持锁让出、跨 hart 所有权及非法调用 fail-stop；中断测试验证每 hart 真实周期 tick 与 PLIC context；Trap 测试验证寄存器保存和异常 fail-stop；用户 Trap 测试验证真实 U-mode、`ecall`、页表切换、跨 hart 系统调用恢复、寄存器保持和非法返回 fail-stop；系统调用测试验证并发注册、上下文分发、参数读取及错误路径；进程基础测试验证 PCB、PID、跨 hart 迁移和资源回收；进程生命周期测试验证无丢失唤醒的阻塞、父子退出等待、用户状态复制和非法锁上下文；系统收养者测试验证普通父进程退出时把存活及 ZOMBIE 子进程重挂接到 PID 1、无丢失唤醒地回收退出状态，并覆盖资源恢复和非法注册/退出 fail-stop；进程终止测试验证运行态、睡眠态、僵尸态、自杀、PID 1 保护、资源恢复及非法上下文 fail-stop；调度器测试验证真实 RV64 上下文切换、多 hart 排他调度、主动让出和空队列；抢占测试使用 4 个不主动让出的 U-mode CPU 密集进程占满 4 hart，验证第 5 个进程只能依靠时钟抢占运行，并覆盖跨 hart 恢复、寄存器保持、非法上下文 fail-stop 与关闭时钟后的饥饿见证；fork 测试验证父子返回语义、Trap 上下文清理、地址空间隔离、I/O 引用生命周期及多阶段失败回滚；exec 测试验证 ELF 校验、段权限、BSS、参数栈、原子映像替换、I/O 保留和多类失败回滚；首次用户进程测试验证常驻 PID 1、`/init` 参数、A/B 初始化顺序、多阶段资源回滚和非法调用 fail-stop。每组测试均包含故障注入或反向检查。

## 验收标准

- RV64 freestanding ELF 能独立链接，入口为 `0x80000000`，不存在未解析符号。
- QEMU 4-hart 正向启动测试退出码为 0。
- 故障注入镜像必须被反向测试判定为失败。
- 实现不依赖宿主 libc，A 源码不直接包含 `kernel/io` 私有头文件；生产 ELF 通过公共契约链接真实 B 对象。
- 后续扩展 `kernel_main` 时必须保持 `docs/INTEGRATION.md` 的公共初始化顺序。
- PID 1 只能由 hart 0 创建一次，且 `filesystem_init_late` 必须在可睡眠的 PID 1 调度上下文执行。
- PID 1 必须保持常驻并作为系统收养者回收普通父进程退出后留下的孤儿进程。
- 内核日志必须只通过 B 的公共 UART 字符接口输出；普通日志不得交错，panic 必须在持锁故障路径中仍可输出并停机。
- 生产镜像必须从文件系统加载 `/init` 和 `/sh`，通过 UART 外部中断接收 `help`，唤醒控制台读取并返回下一次 Shell 提示符。
