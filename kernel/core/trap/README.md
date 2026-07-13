# kernel/core/trap

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-trap`

## 模块职责

- 实现内核异常入口和用户异常入口。
- 分发异常、中断和系统调用。
- 完成用户态返回路径。

## 模块不负责什么

- 不实现具体文件类系统调用。
- 不实现 UART、块设备或文件系统逻辑。
- 不管理文件描述符表。

## 对外提供哪些接口

- `trap_system_init`
- `trap_cpu_init`
- `trap_handle_user`
- `trap_handle_kernel`
- `trap_return_to_user`

## 依赖 B 的哪些接口

- Trap 分发中的文件类系统调用只通过 B 注册到系统调用核心。
- 不直接调用 B 的具体 sys_read/sys_open 私有函数。

## 验收标准

- 本阶段只声明公共接口。
- 后续实现必须通过 `syscall_dispatch` 进入系统调用框架。
- 不直接 include `kernel/io/file_syscalls` 私有实现。

