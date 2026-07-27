# kernel/core/arch/riscv

- 模块负责人：A
- 当前状态：启动所需架构基础已实现
- 后续建议分支：`feat/a-boot`

## 模块职责

- 封装 RISC-V 架构相关的 CSR、hart、本地中断和特权级切换逻辑。
- 为启动、Trap、调度和中断模块提供架构支撑。
- 管理多核 hart 初始化约定。

## 模块不负责什么

- 不实现设备驱动、文件系统或用户态程序。
- 不实现系统调用具体业务处理函数。
- 不定义 B 模块的私有数据结构。

## 对外提供哪些接口

- `csr.h` 向 A 的私有模块提供 S Mode CSR 读取、内存屏障和 `wfi` 辅助函数。
- 本模块不暴露新的公共头文件，B 不应包含 `csr.h`。

## 依赖 B 的哪些接口

- 本模块不直接依赖 B 私有实现。
- 启动链路需要控制台时，只能经由 `kernel/include/api/io/console.h`。

## 验收标准

- 启动代码可配置 M/S 切换所需 CSR，并在 S Mode 读取 `sstatus`、`sie` 和 `satp`。
- 多 hart 启动时每个 hart 使用独立栈，越界 hart 停留在 M Mode 等待。
- 架构私有定义不泄漏到公共 API。
- 不直接 include `kernel/io/*` 下的文件。
