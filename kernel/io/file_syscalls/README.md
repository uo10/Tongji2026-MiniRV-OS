# kernel/io/file_syscalls

- 模块负责人：B
- 当前状态：未实现
- 后续建议分支：`feat/b-file-syscalls`

## 模块职责

- 实现 `read`、`write`、`open`、`close`、`create`、`unlink`、`mkdir`、`chdir`、`dup`、`pipe`、`fstat`。
- 将文件类系统调用注册到 A 的系统调用分发器。

## 模块不负责什么

- 不实现系统调用号读取和分发表调度。
- 不实现 Trap 入口。
- 不直接访问 PCB 私有字段。

## 对外提供哪些接口

- `file_syscalls_register`

## 依赖 A 的哪些接口

- `syscall_register`
- `syscall_get_i32`
- `syscall_get_address`
- `syscall_get_string`
- `process_current_io`
- `copy_from_user`
- `copy_to_user`

## 验收标准

- 本阶段只声明职责。
- 文件系统调用不得直接解引用用户虚拟地址。
- 注册失败必须返回负数错误码。

