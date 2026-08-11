# kernel/io/console

- 模块负责人：B
- 当前状态：输入编辑、环形缓冲区、阻塞读取和用户复制读写已实现
- 后续建议分支：`feat/b-console`

## 模块职责

- 实现控制台初始化。
- 管理控制台输入缓冲区、回车、退格和 Ctrl 组合键。
- 实现控制台读写。

## 模块不负责什么

- 不实现用户指针检查和用户地址空间遍历。
- 不实现系统调用分发器。
- 不实现进程调度。

## 对外提供哪些接口

- `console_system_init`
- `console_read`
- `console_write`

## 依赖 A 的哪些接口

- `copy_from_user`
- `copy_to_user`
- `spinlock_*`
- `process_sleep`
- `process_wakeup`

## 验收标准

- Host 控制台、用户复制和 QEMU 轮询测试必须通过。
- 控制台不得直接解引用用户虚拟地址。
- 需要等待输入时必须遵守 A 的 sleep/wakeup 约定。
