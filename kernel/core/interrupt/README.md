# kernel/core/interrupt

- 模块负责人：A
- 当前状态：机器时钟桥接、Supervisor tick、用户态抢占时钟与 PLIC 基础已实现
- 当前分支：`feat/a-preemption`

## 模块职责

- 初始化时钟中断和 PLIC。
- 维护中断开关状态。
- 为 Trap 分发提供硬件中断基础。
- 为用户 Trap 的抢占决策提供每 hart 周期 tick。

## 模块不负责什么

- 不实现 UART 中断处理的设备内部逻辑。
- 不实现磁盘中断处理的块设备内部逻辑。
- 不实现控制台输入解析。
- 不实现完整内核/用户 Trap 入口或系统调用分发。

## 实现方式

- M Mode 为每个 hart 配置独立 `mtimecmp` 和 `mscratch`。
- 机器时钟向量重新装载比较值，并通过 SSIP 转发给 S Mode。
- S Mode 清除 SSIP 后更新每 hart tick 计数。
- 同一个时钟处理函数只负责确认中断和记账；是否抢占由 Trap 根据原特权级决定。
- 来自 U-mode 的时钟 Trap 在记账后进入调度器，来自 S-mode 的时钟 Trap 不切换执行流。
- PLIC 使用 QEMU virt 的 Supervisor context：`2 * hart_id + 1`。
- PLIC 初始化全部有效中断源优先级，并按 hart 管理 enable、threshold、claim 和 complete。
- 重复初始化、非法 PLIC source 和错误初始化顺序进入 fail-stop。
- 生产启动只建立中断硬件状态；Trap 模块完成前不打开全局 S 中断。

## A 私有接口

- `interrupt_system_init`
- `interrupt_cpu_init`
- `interrupt_enable_timer` / `interrupt_disable_timer`
- `interrupt_enable_external` / `interrupt_disable_external`
- `interrupt_enable_source` / `interrupt_disable_source`
- `interrupt_claim` / `interrupt_complete`
- `interrupt_handle_timer`
- `interrupt_timer_ticks`

本阶段不增加公共头文件。后续由 Trap 分发和经过评审的设备中断注册机制接入。

## 依赖 B 的哪些接口

- 后续设备中断分发需要与 B 的 UART 和块设备模块协作。
- 只能通过公共 API 或后续约定的中断注册机制协作，不直接访问 B 私有结构。

## 验收标准

- 4 hart 必须分别收到并处理至少三个真实周期中断。
- 4 hart 用户进程必须能够被真实周期时钟抢占；关闭用户时钟后对应饥饿见证必须稳定成立。
- 每个 hart 的 PLIC enable context 必须可以独立启停中断源。
- 无待处理中断时 PLIC claim 必须返回 `0`。
- 非法 PLIC source 必须进入 fail-stop。
- 故障注入镜像必须被反向测试识别。
- 生产 ELF 必须包含中断基础符号且不存在未解析符号。
- boot、memory、VM、sync 和公共头文件检查不得回归。
- 不得包含 UART 或 VirtIO 设备内部处理逻辑。

运行：

```powershell
make -C boot test-interrupt
make -C boot test-preemption
```
