# kernel/core/syscall

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-syscall-core`

## 模块职责

- 读取系统调用号。
- 获取系统调用参数。
- 维护系统调用分发表。
- 提供系统调用处理函数注册机制。

## 模块不负责什么

- 不实现 read、write、open、close 等文件类系统调用业务。
- 不实现文件系统、inode、file 或目录项。
- 不直接访问用户地址，字符串和缓冲区参数必须通过 usercopy 约定处理。

## 对外提供哪些接口

- `syscall_system_init`
- `syscall_dispatch`
- `syscall_register`
- `syscall_get_i32`
- `syscall_get_address`
- `syscall_get_string`

## 依赖 B 的哪些接口

- `file_syscalls_register`

## 验收标准

- 本阶段只声明公共接口。
- 后续 B 的文件类系统调用必须通过 `syscall_register` 注册。
- 系统调用表不暴露给 B 直接修改。

