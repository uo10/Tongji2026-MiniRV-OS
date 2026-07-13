# kernel/core/sync

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-sync`

## 模块职责

- 实现自旋锁、睡眠锁和锁持有检查。
- 管理关中断、开中断和 CPU 中断嵌套状态。
- 为 sleep/wakeup 基础机制提供同步支撑。

## 模块不负责什么

- 不实现控制台输入缓冲区。
- 不实现缓冲区缓存的替换策略。
- 不实现文件系统事务。

## 对外提供哪些接口

- `spinlock_init`
- `spinlock_acquire`
- `spinlock_release`
- `spinlock_holding`
- `sleeplock_init`
- `sleeplock_acquire`
- `sleeplock_release`

## 依赖 B 的哪些接口

- 同步原语本身不依赖 B。
- 调试输出如有需要，只能经由 A 日志模块间接使用 `uart_put_char`。

## 验收标准

- 本阶段只提供不透明类型声明和函数原型。
- `struct spinlock` 与 `struct sleeplock` 的完整定义后续只能放在 A 私有目录。
- B 不得修改锁实现。

