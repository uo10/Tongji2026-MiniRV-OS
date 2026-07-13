# UART 和 Console Host 单元测试文档

## 1. 测试结构

```
tests/host/
├── test_utils.h              # ASSERT_EQ / ASSERT_TRUE / ASSERT_MEM_EQ 宏
├── test_console.c            # Console 纯逻辑测试（15 个用例）
├── test_uart.c               # UART 寄存器访问测试（4 个用例）
├── test_usercopy.c           # 用户复制接口 + console_write 测试（7 个用例）
└── mocks/
    ├── mock_spinlock.h       # struct spinlock 完整定义（单线程空操作）
    ├── mock_spinlock.c       # spinlock_init/acquire/release/holding
    ├── mock_process.h        # process_sleep/wakeup 调用计数器
    ├── mock_process.c        # 桩实现 + process_current_address_space
    ├── mock_usercopy.h       # copy_to_user / copy_from_user 可配置桩
    ├── mock_usercopy.c       # memcpy 实现 + 失败模式开关
    ├── mock_uart_mmio.h      # UART 寄存器 mock（FIFO 队列模拟）
    └── mock_uart_mmio.c      # 寄存器读写 + 发送缓冲区记录
```

## 2. 被 Mock 的依赖

| 依赖 | Mock 策略 | 说明 |
|------|----------|------|
| `spinlock_*` | 空操作 | 单线程测试安全，但不能验证并发正确性 |
| `process_sleep` | 释放+重获锁，递增计数器 | 不真正睡眠；测试验证调用次数 |
| `process_wakeup` | 递增计数器 | 验证每次提交完整行触发一次唤醒 |
| `process_current_address_space` | 返回固定非 NULL 指针 | 避免 console_read/write 提前返回 -EFAULT |
| `copy_to_user` | memcpy + 捕获到 mock 缓冲区 | 可配置失败模式（`mock_usercopy_mode < 0`） |
| `copy_from_user` | memcpy | 可配置失败模式 |
| `uart_read_register` | 函数指针 → `mock_uart_reg_read` | 模拟 NS16550A 寄存器（LSR/RHR/IER） |
| `uart_write_register` | 函数指针 → `mock_uart_reg_write` | 捕获发送字符到 `mock_uart_tx_buffer` |

UART MMIO mock 仅在 `MINIRV_TEST` 下通过函数指针注入，正式内核构建走直接 MMIO，零开销。

## 3. 每个测试覆盖什么

### test_console（15 个用例）

| 测试 | 覆盖内容 |
|------|----------|
| `input abc without newline -> not readable` | 未提交行不可读 |
| `input abc\n -> read abc\n` | 回车提交行 |
| `input abc\r -> read abc\n` | \r 归一化为 \n |
| `abc + Backspace + d + Enter -> abd\n` | 退格键 (0x08) 删除编辑中字符 |
| `abc + Delete + d + Enter -> abd\n` | 删除键 (0x7f) 同退格 |
| `committed line not affected by backspace` | 已提交行不受后续退格影响 |
| `one\ntwo\n -> two separate reads` | 连续多行正确分隔 |
| `read truncated` | 读取长度小于一行时行为正确 |
| `ring buffer wraparound` | 累计读写超过 256 字节（2x 缓冲区）后仍正确 |
| `buffer full: no overflow` | 缓冲区满时不覆盖未读数据 |
| `one wakeup per line` | 每行提交触发一次 process_wakeup |
| `console_read via copy_to_user` | console_read 通过 mock copy_to_user 返回数据 |
| `copy_to_user failure -> error` | copy_to_user 失败时返回错误码 |
| `length=0 returns 0` | 零长度读取的正确边界条件 |
| `empty buffer returns 0` | console_read_kernel 空缓冲返回 0 |

### test_uart（4 个用例）

| 测试 | 覆盖内容 |
|------|----------|
| `no DATA_READY -> -1` | LSR 无数据就绪时 uart_try_get_char 返回 -1 |
| `DATA_READY + RHR='A' -> 'A'` | 有数据时正确读取字符 |
| `FIFO 'abc\n' -> console reads 'abc\n'` | uart_handle_interrupt 读空 FIFO 并送入控制台 |
| `empty FIFO is no-op` | 空 FIFO 中断处理不崩溃 |

### test_usercopy（7 个用例）

| 测试 | 覆盖内容 |
|------|----------|
| `copy_to_user success` | 数据正确复制到用户空间 |
| `copy_to_user failure` | 失败时返回错误码 |
| `copy_from_user success` | 数据正确从用户空间复制 |
| `copy_from_user failure` | 失败时返回错误码 |
| `console_write output` | 数据通过 copy_from_user → uart_put_char |
| `console_write partial` | 超过 64 字节块大小的数据分块处理 |
| `console_write copy_from_user failure` | 失败时返回错误码 |

## 4. 如何运行

### 前置条件

需要 GCC（或兼容的 C 编译器）和 Make。在 Windows 上推荐 MSYS2：

```bash
# MSYS2 UCRT64 环境
pacman -S mingw-w64-ucrt-x86_64-gcc make
```

### 运行测试

```bash
# 从仓库根目录
make test-console      # Console 测试
make test-uart         # UART 测试
make test-usercopy     # 用户复制 + console_write 测试
make test-io           # 全部 I/O 测试
make test-all          # 契约检查 + 全部测试
make clean-test        # 清理测试产物
```

### 编译选项

所有测试使用：
- `-std=c11 -Wall -Wextra -Werror`
- `-DMINIRV_TEST` — 启用 UART MMIO mock 和测试辅助函数
- `-I .` — 从仓库根目录解析 include 路径
- `-include tests/host/mocks/mock_spinlock.h` — 为生产代码编译提供完整 `struct spinlock` 定义

## 5. 当前测试无法覆盖什么

| 无法覆盖的内容 | 原因 | 后续验证方式 |
|--------------|------|-------------|
| 真实 UART 硬件中断 | 无 QEMU，无 RISC-V CPU | QEMU 集成测试中验证 |
| 并发安全 | 单线程 Host 锁为空操作 | QEMU 多核 + 真实自旋锁 |
| PLIC 中断路由 | 依赖 A 的中断框架 | QEMU 集成测试 |
| 中断嵌套和优先级 | 需要 RISC-V 中断控制器 | QEMU + PLIC |
| 定时器中断 | 依赖 A 的时钟模块 | 完整内核集成测试 |
| 多进程同时读写控制台 | 需要调度器 | 多进程 QEMU 测试 |
| 用户空间页错误恢复 | 需要页表和 trap 框架 | QEMU + 页表 + trap |
| UART 波特率配置 | QEMU 自动处理 | 真实硬件测试 |
| DLAB / 分频器配置 | 不需要（QEMU 默认） | 真实硬件测试 |

## 6. 后续接入 QEMU 集成测试

当 A 完成以下模块后，可在 QEMU 上进行集成测试：

1. **`feat/a-boot`** — RISC-V 启动入口 + 链接脚本
2. **`feat/a-sync`** — 真实自旋锁
3. **`feat/a-interrupt`** — 中断分发（PLIC）
4. **`feat/a-process`** — 进程 + sleep/wakeup
5. **`feat/a-trap`** — 用户空间 trap 处理

集成测试时：
- 移除 `-DMINIRV_TEST`，使用真实内核构建
- 运行 `qemu-system-riscv64 -machine virt -kernel kernel.elf -nographic`
- 所有 Host 单元测试的逻辑已在 QEMU 中得到验证

### 集成测试步骤

```bash
# 1. 构建内核（由 A 和 B 协作完成）
make kernel

# 2. 在 QEMU 中启动
qemu-system-riscv64 -machine virt -kernel build/kernel.elf -nographic

# 3. 交互式验证 UART/Console
#    - 键盘输入回显
#    - 退格编辑
#    - 换行提交
#    - shell 命令解析和输出
```
