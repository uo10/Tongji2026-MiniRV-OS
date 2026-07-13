# boot

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-boot`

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

## 对外提供哪些接口

- 本阶段不提供可链接实现。
- 后续启动代码负责组织公共初始化顺序，并调用公共接口完成系统启动。

## 依赖 B 的哪些接口

- `uart_init_early`
- `console_system_init`
- `block_device_system_init`
- `buffer_cache_system_init`
- `filesystem_init_early`
- `file_syscalls_register`

## 验收标准

- 本阶段仅包含职责说明，不包含 `.c` 或 `.S` 实现。
- 后续实现必须保持初始化顺序与 `docs/INTEGRATION.md` 一致。
- 不直接包含 `kernel/io` 私有头文件。

