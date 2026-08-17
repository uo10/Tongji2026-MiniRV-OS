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

## 当前阶段：Web 可视化

- 本阶段以 `feat/b-fs-journal` 为开发基线，允许新增 `demo-server/` 和 `web/`。
- Web 展示的数据必须来自真实运行的 QEMU/MiniRV-OS；Host Bridge 只能采集、转发和整理真实数据。
- 不允许伪造、硬编码或在 Host 侧推演进程、内存、文件系统和系统调用数据。
- 不允许修改 Shell 的命令解析与执行逻辑。
- 不允许绕过或改变 `/init → /sh → fork/exec → syscall → FS` 生产链路。
- 内核修改仅限增加只读 observability/event 埋点；埋点不得改变调度、内存、进程、syscall、文件系统或设备 I/O 的原有语义。
- A/B 已完成的私有实现必须原样保留并通过公共接口连接；A 的生产实现不得直接包含 B 私有头文件，反之亦然。
- B 的过渡测试桩不得进入生产构建；Web 和 Host Bridge 也不得成为生产内核、用户程序或文件系统镜像的构建依赖。
- 不直接合并到 `main`。

## Web 阶段建议目录结构

```text
demo-server/
├── src/
│   ├── qemu/           # QEMU 进程与串口连接
│   ├── observability/  # 真实事件的解析、校验与只读状态投影
│   └── api/            # 面向 Web 的只读 HTTP/WebSocket 接口
└── tests/              # Host Bridge 协议与真实数据回放测试
web/
├── src/
│   ├── api/            # demo-server 客户端
│   ├── views/          # 进程、内存、文件系统、syscall 可视化
│   └── components/     # 无 OS 语义的通用展示组件
└── tests/              # 前端展示与协议兼容性测试
docs/
└── web-observability.md # 事件格式、字段语义与数据来源说明
```

## Web 阶段模块边界

- `kernel/` 只产生真实、只读事件；不得依赖 `demo-server/` 或 `web/`。
- `demo-server/` 是 QEMU/MiniRV-OS 与浏览器之间的 Host Bridge，负责启动或连接真实 QEMU、采集串口/事件、校验协议并提供只读接口；不得实现或替代任何内核、Shell、syscall 或文件系统语义。
- `web/` 只依赖 `demo-server/` 的只读接口并负责展示；不得直接读取或修改镜像，不得自行生成 OS 状态。
- 事件公共契约应记录在公共文档中；涉及内核公共头文件、用户 ABI 或顶层构建接口的修改，仍须遵守公共接口分支和目录所有权规则。
- 依赖方向固定为 `kernel/QEMU → demo-server → web`，观测链路故障不得反向影响 MiniRV-OS 的正常启动和执行。
