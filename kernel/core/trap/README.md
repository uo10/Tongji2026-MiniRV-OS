# kernel/core/trap

- 模块负责人：A
- 当前状态：内核 Trap 入口、时钟分发和异常 fail-stop 已实现；用户 Trap 待进程基础完成
- 后续建议分支：`feat/a-trap`

## 模块职责

- 实现内核异常入口和用户异常入口。
- 分发异常、中断和系统调用。
- 完成用户态返回路径。

## 模块不负责什么

- 不实现具体文件类系统调用。
- 不实现 UART、块设备或文件系统逻辑。
- 不管理文件描述符表。

## 实现方式

- `kernel_trap_vector` 在当前内核栈保存并恢复全部通用寄存器。
- `trap_cpu_init` 先安装 `stvec`，再启用 Supervisor 时钟和全局 S 中断。
- 每个 hart 独立记录最近一次 `scause`、`sepc`、`stval` 和 `sstatus`。
- Supervisor 软件中断交给 interrupt 模块更新 tick。
- 外部中断执行 PLIC claim；没有已注册设备处理器时完成中断并 fail-stop。
- 内核异常、未知中断和错误初始化顺序均进入关闭中断的 fail-stop。

## 已实现接口

- `trap_system_init`
- `trap_cpu_init`
- `trap_handle_kernel`

## 预留但尚未实现接口

- `trap_handle_user`
- `trap_return_to_user`

用户入口和返回需要 PCB、每进程内核栈、用户页表切换、Trap frame 和系统调用核心。
这些依赖完成前，不使用内核页表或固定返回路径伪造用户态执行。

## 依赖 B 的哪些接口

- Trap 分发中的文件类系统调用只通过 B 注册到系统调用核心。
- 不直接调用 B 的具体 sys_read/sys_open 私有函数。
- 当前内核 Trap 基础不依赖 B。

## 验收标准

- 4 hart 必须分别通过生产 Trap 向量处理真实时钟中断。
- Trap 前后的通用寄存器必须完整保持。
- Trap 记录必须包含正确的中断原因、内核来源标志和异常 PC。
- 非法指令必须进入 fail-stop，不能继续执行。
- 故障注入镜像必须被反向测试识别。
- 生产 ELF 必须包含内核 Trap 符号且不存在未解析符号。
- boot、memory、VM、sync、interrupt 和公共头文件检查不得回归。
- 后续用户系统调用必须通过 `syscall_dispatch` 进入系统调用框架。
- 不直接 include `kernel/io/file_syscalls` 私有实现。

运行：

```powershell
make -C boot test-trap
```
