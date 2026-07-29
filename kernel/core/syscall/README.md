# kernel/core/syscall

- 模块负责人：A
- 当前状态：系统调用注册、分发与参数读取核心已实现
- 当前分支：`feat/a-syscall-core`

## 模块职责

- 维护最多 `MINIRV_MAX_SYSCALLS` 项的系统调用注册表。
- 按 RISC-V 调用上下文中的系统调用号查找并调用处理函数。
- 将处理函数返回值写回当前系统调用上下文。
- 提供整数、地址和用户字符串参数读取。
- 为 Trap 模块提供 A 私有的调用上下文交接接口。

## 模块不负责什么

- 不实现 `read`、`write`、`open`、`close` 等文件类处理函数。
- 不实现 `fork`、`exit`、`wait`、`exec` 等进程类处理函数。
- 不定义用户 Trap 帧、PCB、文件描述符、inode 或 file。
- 不直接访问用户虚拟地址，字符串参数通过 `copy_string_from_user` 读取。
- 当前不接入用户态 `ecall`；该步骤依赖后续进程 Trap 帧和返回路径。

## 实现文件

- `syscall.c`：初始化、并发安全注册、分发和参数读取。
- `syscall_internal.h`：Trap 与系统调用核心之间的 A 私有上下文。
- `tests/syscall_smoke.c`：4 hart 正向、并发和故障场景。
- `tests/run_syscall_tests.ps1`：符号、链接、QEMU 正反向测试。

## 对外提供哪些接口

- `syscall_system_init`
- `syscall_dispatch`
- `syscall_register`
- `syscall_get_i32`
- `syscall_get_address`
- `syscall_get_string`

公共声明保持在 `kernel/include/api/core/syscall.h`，本分支没有修改公共接口。

## 依赖 B 的哪些接口

- B 后续通过 `file_syscalls_register` 调用 `syscall_register`。
- 系统调用核心自身不包含或调用 B 的私有实现。

## 行为约定

- 系统调用编号 `0` 和超出注册表上限的编号不能注册。
- 空处理函数不能注册；重复编号返回 `MINIRV_EEXIST`。
- 未注册或越界的调用在当前上下文中返回 `MINIRV_ENOSYS`。
- 参数编号范围为 `0` 到 `5`，对应 RISC-V ABI 的 `a0` 到 `a5`。
- 注册表锁只保护函数指针查找，不在执行处理函数期间持有。
- 上下文绑定和分发前后检查使用短暂的中断嵌套临界区，处理函数本身不保持该临界区。
- 调度器切出正在执行系统调用的进程时，通过 A 私有接口暂停上下文绑定。
- 进程在相同或其他 hart 恢复时重新绑定上下文，处理函数可以继续读取参数。
- 同一上下文直接递归调用 `syscall_dispatch` 会 fail-stop。
- 调用上下文和地址空间的所有权不转移，Trap 在分发结束后负责回收。

## 测试与验收标准

- 生产 ELF 保留六个公共符号且不存在未解析符号。
- QEMU 4 hart 并发注册时同一编号恰好成功一次。
- 每个 hart 能独立读取整数、地址和用户字符串参数并回写返回值。
- 外层上下文暂停后可执行另一调用，再恢复外层上下文，模拟处理函数睡眠和调度恢复。
- hart 0 创建并暂停的上下文可由 hart 1 恢复、分发并结束。
- 非法注册、重复注册、越界参数、未知调用和无效用户字符串返回约定错误。
- 未初始化使用、缺少上下文和递归分发必须进入 fail-stop。
- 故障注入镜像必须被反向测试识别为失败。
- 不依赖宿主 libc，不包含 `kernel/io` 私有头文件。

## 后续工作

- 进程模块提供当前地址空间和每进程 Trap 帧。
- 用户 Trap 入口把 `a0` 至 `a5`、`a7` 填入 `struct syscall_context`。
- 分发完成后把 `return_value` 写回用户 `a0` 并推进 `sepc`。
- A 注册进程类处理函数，B 通过 `file_syscalls_register` 注册文件类处理函数。
