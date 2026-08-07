# 第二阶段 A/B 集成工作与修改需求

## 当前阻塞

仓库中 `boot/` 和 `kernel/core/` 尚无生产 C/汇编实现，顶层 `kernel`、`qemu`
仍只输出提示。因此 B 的 ELF 和 Shell 已生成并写入镜像，但没有执行它们所需的
Supervisor/User Mode 核心链路。

## A 需要完成的模块

1. `boot/`：RISC-V 入口、栈、BSS、M→S 切换、内核链接脚本。
2. memory/vm：页分配、内核页表、用户地址空间、映射、权限和 usercopy。
3. sync/interrupt：spinlock、sleeplock、sleep/wakeup、timer、PLIC。
4. trap：用户 `ecall`、异常/中断保存、恢复和 `sret`。
5. syscall core：参数读取、分发表、返回值和处理函数注册。
6. process/scheduler：PCB、内核栈、上下文切换、fork/exit/wait、僵尸回收。
7. exec：ELF64 解析、地址空间替换、用户栈和参数。
8. 正式顶层构建：`make kernel`、`make qemu` 和 fs.img 挂载。

## 启动顺序

必须遵循：

```text
uart_init_early
→ memory / vm / process / scheduler / trap / syscall 初始化
→ console_system_init
→ block_device_system_init
→ buffer_cache_system_init
→ filesystem_init_early
→ file_syscalls_register
→ 在可睡眠上下文调用 filesystem_init_late
→ process_create_first_user（加载 /init）
→ scheduler_run
```

`filesystem_init_late` 必须早于第一次 `process_io_create` 和
`vfs_open_kernel`。任何初始化错误都应中止启动，不得忽略。

## 系统调用与 Trap ABI

- 用户态：`a7=系统调用号`，`a0-a5=参数`，`a0=返回值`。
- Trap 处理 `ecall` 后必须将用户 PC 增加 4。
- A 注册 `fork/exit/wait/exec`（编号 1～4）；B 的
  `file_syscalls_register` 注册编号 5～15。
- `syscall_get_i32/address/string` 从当前用户 Trapframe 和地址空间安全取参。
- `process_current_address_space`、`process_current_io` 必须返回当前进程对象。
- `copy_from_user/copy_to_user/copy_string_from_user` 必须检查页表、权限、跨页和
  地址溢出，失败返回 `EFAULT`。

## ELF exec

A 使用 B 的：

```text
vfs_open_kernel
vfs_read_at
vfs_close_kernel
```

读取绝对路径 ELF。加载器必须：

- 校验 ELF64、小端、RISC-V、可执行类型和程序头边界；
- 对每个 `PT_LOAD` 检查文件范围、虚拟地址溢出和重叠；
- 按 `PF_R/PF_W/PF_X` 建立用户映射；
- 复制 `p_filesz` 并清零 `p_memsz-p_filesz`；
- 接受入口 `0x10000`，拒绝映射零页和内核地址；
- 失败时销毁新地址空间并保留旧进程映像；
- 成功后原子替换地址空间并设置用户 PC。

## 用户栈和进程入口

- 栈按 16 字节对齐并包含 guard page。
- 将路径参数复制到新地址空间，最多 16 个参数。
- `argv[argc] == NULL`，进入 `_start` 时 `a0=argc`、`a1=argv`。
- 首进程加载 `/init`，并通过 `process_io_create` 获得根 cwd 和 console fd 0/1/2。

## 进程 I/O 生命周期

- fork：复制地址空间后调用 `process_io_clone`；父进程返回子 PID，子进程返回 0。
- exec：保留现有 `process_io`，只替换地址空间。
- exit：不持进程自旋锁调用 `process_io_destroy`，随后进入 ZOMBIE。
- wait：阻塞回收子进程并通过 usercopy 写回退出状态。
- `process_io` 和 `vfs_file` 对 A 保持不透明，不得访问 B 私有字段。

## 构建与 QEMU

- 正式内核必须链接 A 的 boot/core 和 B 的 kernel/io，不链接测试桩。
- QEMU `virt` 需要把 `fs.img` 作为 legacy virtio-mmio 块设备挂载。
- 正式启动使用 `make fs-image` 的用户镜像；底层分配测试使用
  `make fs-image-empty`，两者不可混用。

## 联调完成标准

1. `make kernel` 和 `make qemu` 为真实目标，不再输出占位提示。
2. 启动后 `/init` 成功 exec `/sh` 并显示提示符。
3. echo、文件重定向、cat、mkdir、cd、rm、管道全部通过。
4. 连续 100 次命令无 fd、文件表、页或进程泄漏。
5. 重启后文件内容可读回。
6. 再执行三轮第一/第二阶段完整回归，无新增失败。

现有 B 公共接口足以支撑上述集成；A 的页表映射、Trapframe 和 exec 辅助函数应
作为 A 私有接口实现。若确需修改公共头文件，必须另建
`chore/shared-interface-*` 分支评审，不能临时 `extern` 或访问 B 私有结构。
