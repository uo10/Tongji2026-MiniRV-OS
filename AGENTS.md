# MiniRV-OS Codex 开发规则

## 全局规则

- MiniRV-OS 从零实现，只参考 xv6 的设计思想，不导入 xv6 完整源码。
- 内核使用 C 和 RISC-V 汇编。
- 内核不使用 C++ 运行时。
- 内核不依赖宿主 libc。
- 公共接口修改必须使用独立分支，分支名格式为 `chore/shared-interface-功能名称`。
- 不允许跨模块使用临时 `extern` 绕过公共接口。
- 不允许访问其他模块的私有结构。
- 不创建固定返回值的假实现来绕过链接或测试。

## 目录所有权

- `boot/` 与 `kernel/core/` 由成员 A 负责。
- `kernel/io/`、`user/` 与 `mkfs/` 由成员 B 负责。
- `kernel/include/base/`、`kernel/include/api/`、`user/include/`、公共文档和 `Makefile` 属于公共文件。

## 公共接口

- A 提供给 B 的接口放在 `kernel/include/api/core/`。
- B 提供给 A 的接口放在 `kernel/include/api/io/`。
- 双方共享基础类型、错误码和常量放在 `kernel/include/base/`。
- 用户 ABI 放在 `user/include/`。

## 当前阶段限制

- 不实现启动汇编、页分配器、页表、调度器、文件系统、UART、控制台或系统调用。
- 不创建前端、Host Bridge、`demo-server/` 或 `web/`。
- 不定义完整 PCB、inode 或 file。
- 不直接合并到 `main`。

