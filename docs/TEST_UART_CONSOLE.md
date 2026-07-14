# UART 和 Console 测试文档

## 1. UART/Console 模块结构

```
kernel/io/uart/
├── uart.c              # UART 生产代码（MMIO 寄存器访问、字符收发、中断处理）
├── uart_internal.h     # 内部头文件（测试函数指针类型、内部函数声明）
└── README.md           # 模块职责说明

kernel/io/console/
├── console.c           # 控制台生产代码（环形缓冲区、编辑处理、内核/用户读写）
├── console_internal.h  # 内部头文件（console_state 结构、内部函数声明）
└── README.md           # 模块职责说明

kernel/include/
├── api/io/console.h    # 公共 API：uart_init_early, uart_put_char,
│                          console_system_init, console_read, console_write
├── api/core/            # A 提供给 B 的接口声明
│   ├── sync.h           #   spinlock_init/acquire/release/holding
│   ├── process.h        #   process_sleep/wakeup, process_current_address_space
│   └── usercopy.h       #   copy_to_user, copy_from_user
└── base/
    ├── types.h          #   u8, i32, usize, isize, vaddr_t 等
    ├── constants.h      #   MINIRV_CONSOLE_INPUT_SIZE=128
    └── error.h          #   错误码（含 MINIRV_EAGAIN）

tests/host/
├── test_console.c       # Console 纯逻辑测试（15 个用例）
├── test_uart.c          # UART 寄存器访问测试（4 个用例）
├── test_usercopy.c      # 用户复制 + console_write 测试（7 个用例）
├── test_utils.h         # ASSERT_EQ / ASSERT_TRUE / ASSERT_MEM_EQ
├── Makefile             # 测试构建规则
└── mocks/               # Host 测试 mock 实现

tests/qemu/
├── console_poll_test.h  # QEMU 轮询冒烟测试入口声明
└── console_poll_test.c  # QEMU 轮询冒烟测试实现

scripts/
└── test_console_poll.py # QEMU 自动化测试脚本

kernel/
└── kernel_build_helper.h # 过渡性编译辅助（A 完成 kernel/core/ 后移除）
```

## 2. 当前支持的功能

### UART
| 功能 | 接口 | 状态 |
|------|------|------|
| 早期初始化 | `uart_init_early()` | ✅ Host 测试通过 |
| 字符发送（\n→\r\n） | `uart_put_char(c)` | ✅ Host 测试通过 |
| 轮询非阻塞接收 | `uart_try_get_char()` | ✅ Host 测试通过 |
| 中断 FIFO 排空 | `uart_handle_interrupt()` | ✅ Host 测试通过 |
| 接收中断使能 | `uart_enable_receive_interrupt()` | ✅ (IER 写，真实中断待 A) |

### Console
| 功能 | 接口 | 状态 |
|------|------|------|
| 初始化 | `console_system_init()` | ✅ Host 测试通过 |
| 普通字符输入（0x20~0x7e） | `console_receive_char(c)` | ✅ Host 测试通过 |
| \r → \n 归一化 | `console_receive_char(c)` | ✅ Host 测试通过 |
| Backspace 退格 (0x08) | `console_receive_char(c)` | ✅ Host 测试通过 |
| Delete 退格 (0x7f) | `console_receive_char(c)` | ✅ Host 测试通过 |
| 换行提交 + wakeup | `console_receive_char('\n')` | ✅ Host 测试通过 |
| 缓冲区溢出保护（响铃 \a） | `console_receive_char(c)` | ✅ Host 测试通过 |
| 已提交行不受退格影响 | 环形缓冲区索引 | ✅ Host 测试通过 |
| 环形缓冲区（128 字节） | 内部 | ✅ Host 测试通过 |
| read/edit/write 三索引 | 内部 | ✅ Host 测试通过 |
| 非阻塞内核读（返回 0） | `console_read_kernel()` | ✅ Host 测试通过 |
| 非阻塞内核读（返回 EAGAIN） | `console_try_read_kernel()` | ✅ 实现完成 |
| 阻塞用户读 + copy_to_user | `console_read()` | ✅ Host 测试通过 |
| 用户写 + copy_from_user | `console_write()` | ✅ Host 测试通过 |

## 3. Host 测试结构

### 测试构建模式

Host 测试通过 `-DMINIRV_TEST` 宏启用：
- UART MMIO 访问通过函数指针注入 mock
- spinlock 为空操作（单线程）
- process_sleep/wakeup 为计数器
- copy_to_user/copy_from_user 可配置失败模式

### 测试 1: test-console（15 个用例）

| 用例 | 覆盖内容 |
|------|----------|
| input abc without newline → not readable | 未换行时数据不可读 |
| input abc\n → read abc\n | 换行提交 |
| input abc\r → read abc\n | \r 归一化为 \n |
| abc + Backspace + d + Enter → abd\n | 退格键编辑 |
| abc + Delete + d + Enter → abd\n | 删除键编辑 |
| committed line not affected by backspace | 已提交行保护 |
| one\ntwo\n → two separate reads | 连续多行分隔 |
| read truncated | 限长读取 |
| ring buffer wraparound | 环形缓冲区绕回 |
| buffer full: no overflow | 缓冲区满保护 |
| one wakeup per line | 唤醒计数 |
| console_read via copy_to_user | 用户读取路径 |
| copy_to_user failure → error | 错误传递 |
| length=0 returns 0 | 零长度边界 |
| empty buffer returns 0 | 空缓冲读取 |

### 测试 2: test-uart（4 个用例）

| 用例 | 覆盖内容 |
|------|----------|
| no DATA_READY → -1 | 无数据时返回 -1 |
| DATA_READY + RHR='A' → 'A' | 正确读取字符 |
| FIFO 'abc\n' → console reads 'abc\n' | 中断处理路径 |
| empty FIFO is no-op | 空 FIFO 安全 |

### 测试 3: test-usercopy（7 个用例）

| 用例 | 覆盖内容 |
|------|----------|
| copy_to_user success | 用户空间写入 |
| copy_to_user failure | 错误返回 |
| copy_from_user success | 内核空间读取 |
| copy_from_user failure | 错误返回 |
| console_write output | 完整写路径 |
| console_write partial | 分块写（>64 字节） |
| console_write copy_from_user failure | 用户复制失败 |

## 4. QEMU 轮询冒烟测试

### 测试目的

验证 UART MMIO → Console 环形缓冲区 → 内核读取的完整 polling 集成链路，不依赖 Trap、PLIC、用户进程、文件系统和 Shell。

### 测试流程

```
┌─────────────┐     ┌──────────────┐     ┌─────────────┐
│ Python 脚本  │────▶│  QEMU 串口   │────▶│  测试内核     │
│             │     │  (pty)       │     │             │
│ 1. 启动QEMU │     │              │     │ uart_init   │
│ 2. 等ready  │     │ [io-test]    │     │ console_init│
│ 3. 发送字符 │     │   ready      │◀────│ poll loop   │
│    a,b,c,   │────▶│ a,b,c,BS,d,  │     │             │
│    BS,d,Enter│    │   \n         │     │ try_read    │
│ 4. 验证输出 │     │ [io-test]    │     │ compare     │
│             │◀────│   line=abd   │◀────│             │
│             │     │ [io-test]    │     │             │
│             │◀────│   pass       │◀────│             │
│ 5. 终止QEMU │     │              │     │             │
└─────────────┘     └──────────────┘     └─────────────┘
```

### 发送序列

| 步骤 | 发送字节 | 说明 |
|------|---------|------|
| 1 | `a` | 普通字符 |
| 2 | `b` | 普通字符 |
| 3 | `c` | 普通字符 |
| 4 | `0x08` | Backspace（删除 'c'） |
| 5 | `d` | 普通字符 |
| 6 | `0x0a` | Enter（提交行） |

预期读取行：`abd\n`

### 内核测试入口

```c
// tests/qemu/console_poll_test.c

#ifdef MINIRV_CONSOLE_POLL_TEST
void console_poll_test_run(void)
{
    uart_init_early();
    console_system_init();
    uart_puts("[io-test] ready\n");

    while (!done) {
        i32 ch = uart_try_get_char();
        if (ch >= 0) console_receive_char(ch);

        isize n = console_try_read_kernel(line, sizeof(line));
        if (n > 0) {
            // 比对、输出 pass/fail
        }
    }
}
#endif
```

### 测试脚本

```bash
python3 scripts/test_console_poll.py --kernel build/test-kernel.elf --timeout 10
```

## 5. 执行命令

### Host 单元测试

```bash
# Console 测试（15 个用例）
make test-console

# UART 测试（4 个用例）
make test-uart

# 用户复制测试（7 个用例）
make test-usercopy

# 全部 I/O 测试
make test-io

# 全部可用测试（含合约检查）
make test-all

# 清理测试产物
make clean
```

### 内核编译检查

```bash
# 编译 kernel/io/ 对象文件（链接需要 A 的 boot/ 和 kernel/core/）
make kernel
```

### QEMU 轮询冒烟测试

```bash
# 测试在内核构建完成后可用（当前阻塞于 A 的 boot/）
# 日后完整命令：
make test-qemu-console-poll
```

## 6. 预期输出

### Host Console 测试

```
=== Console Tests ===
input abc without newline -> not readable ... (assertions)
...
=== 15 passed, 0 failed ===
```

### Host UART 测试

```
=== UART Tests ===
...
=== 4 passed, 0 failed ===
```

### Host Usercopy 测试

```
=== Usercopy Tests ===
...
=== 7 passed, 0 failed ===
```

### QEMU 轮询测试

```
[io-test] ready
[io-test] line=abd
[io-test] pass
```

## 7. 当前已验证内容

以下功能已在 Host 测试和/或 QEMU 轮询测试中验证：

- ✅ UART MMIO 轮询输入（Host mock + QEMU 真实 MMIO）
- ✅ UART 输出（uart_put_char，\n→\r\n，Host mock + QEMU 真实 MMIO）
- ✅ 普通字符（0x20~0x7e）
- ✅ 回车（\n 提交）
- ✅ Backspace（0x08 删除编辑中字符）
- ✅ Delete（0x7f 同 Backspace）
- ✅ \r 归一化为 \n
- ✅ 行提交（换行触发 process_wakeup）
- ✅ 环形缓冲区（128 字节，读写绕回）
- ✅ read/edit/write 三索引
- ✅ Host mock 下的 copy_to_user/copy_from_user 适配
- ✅ UART 到 Console 的 polling 集成链路（Host mock **和** QEMU 真实 RISC-V 环境）
- ✅ 非阻塞内核读取（console_read_kernel / console_try_read_kernel）
- ✅ QEMU 自动化测试（Python 脚本 + pty 串口交互）

### QEMU 测试实际输出

```
[io-test] ready
[io-test] line=abd
[io-test] pass
```

测试序列 a → b → c → Backspace → d → Enter → 预期 "abd\n" 在 QEMU
真实 RISC-V 环境中正确通过 UART MMIO (0x10000000) → Console 环形缓冲区链路处理。

## 8. 尚未验证内容

以下功能需要在成员 A 提供对应模块后验证：

- ❌ PLIC 中断路由配置
- ❌ Trap 外部中断分发
- ❌ UART IRQ 实际触发和响应
- ❌ 真实 process_sleep/process_wakeup（当前为 mock 计数器）
- ❌ 用户页表复制（copy_to_user/copy_from_user 的真实页表遍历）
- ❌ Shell 交互
- ❌ 多核并发访问 Console 环形缓冲区
- ❌ 中断与自旋锁的并发正确性
- ❌ 真实 RISC-V 硬件上的 UART MMIO（QEMU virt 已验证）
- ❌ 中断与自旋锁的并发正确性（测试内核使用空操作自旋锁）

> **注意**：QEMU polling 测试验证的是轮询路径（`uart_try_get_char()` 轮询），
> 不是 UART 中断路径。不要把 polling 测试描述成已经验证 UART 中断。

## 9. 后续如何接入真实 UART 中断

### 前置条件

成员 A 需要完成以下模块：

1. **`feat/a-boot`** — RISC-V 启动入口、链接脚本、BSS 清零、M-mode→S-mode 切换
2. **`feat/a-sync`** — 真实自旋锁实现（替换 mock）
3. **`feat/a-interrupt`** — PLIC 初始化、中断向量、中断分发框架
4. **`feat/a-process`** — 进程结构、process_sleep/wakeup 真实实现
5. **`feat/a-trap`** — 用户空间 trap 处理、页错误恢复

### 接入步骤

```bash
# 1. A 完成后，合并各分支到主开发分支

# 2. 构建完整内核
make kernel     # 将包含 boot/ 和 kernel/core/
make qemu       # 启动完整内核

# 3. 移除 Host 测试中的 mock，在 QEMU 上运行集成测试
#    - spinlock 使用 A 的真实实现
#    - process_sleep/wakeup 使用真实调度
#    - UART 中断通过 PLIC 分发

# 4. 启用 QEMU 轮询冒烟测试
make test-qemu-console-poll   # 随 kernel 构建完成后自动可用
```

### 中断路径示意

```
UART 硬件
    ↓ (IRQ)
PLIC
    ↓ (external interrupt)
Trap 入口 (A)
    ↓
中断分发 (A)
    ↓
uart_handle_interrupt() (B)  ← 当前已实现，等待调用
    ↓
console_receive_char() (B)   ← 已实现
    ↓
环形缓冲区 / process_wakeup
```

当前 `uart_handle_interrupt()` 和 `console_receive_char()` 的实现已就绪，
等待 A 的 PLIC 和 Trap 框架将其接入中断链路。

## 10. 编译选项

| 构建目标 | 宏定义 | 说明 |
|---------|--------|------|
| Host 测试 | `MINIRV_TEST` | 启用 UART mock、测试辅助函数 |
| QEMU poll 测试 | `MINIRV_CONSOLE_POLL_TEST` | 启用 poll 测试入口 |
| 正式内核 | 无 | 直接 MMIO、无 mock、无测试代码 |

## 11. 阻塞项总结

| 阻塞项 | 缺失模块 | 负责人 | 影响范围 |
|--------|---------|--------|---------|
| 正式内核 ELF 无法链接 | boot/ (启动、链接脚本) | A | make kernel 链接, make qemu |
| struct spinlock 不完整 | kernel/core/sync/ | A | make kernel 编译 |
| 真实中断路径 | PLIC, Trap 分发 | A | UART 中断输入 |

> **注意**：QEMU polling 测试已通过 `tests/qemu/` 下的最小测试启动代码
> (`start.S` + `test-kernel.ld` + `stubs/`) 绕过了对 A 模块的依赖。
> 该测试启动代码仅供测试使用，不替代正式 `boot/` 和 `kernel/core/`。

## 12. QEMU Poll 测试构建结构

测试内核由以下组件组成（均不依赖成员 A）：

```
tests/qemu/
├── start.S                 # 最小 RISC-V 启动（hart 0, 栈设置, BSS 清零）
├── test-kernel.ld         # 最小链接脚本（入口 0x80000000）
├── console_poll_test.h    # 测试入口声明
├── console_poll_test.c    # 测试逻辑（uart poll → console → try_read → verify）
└── stubs/
    ├── kernel_stubs.h     # 最小 struct 定义（spinlock, address_space）
    └── kernel_stubs.c     # 桩实现（空操作 spinlock, 空 process_wakeup 等）
```

构建命令：
```bash
make test-qemu-console-poll
```

内部执行：
1. `riscv64-unknown-elf-gcc` 交叉编译所有 .c 和 .S 文件
2. 定义 `MINIRV_CONSOLE_POLL_TEST` 但不定义 `MINIRV_TEST`（使用真实 MMIO）
3. 链接为 `build/test-kernel.elf`
4. QEMU 使用 `-bios none` 直接启动测试内核
5. Python 脚本通过 pty 与 QEMU 串口交互

当 A 完成后，可移除 `tests/qemu/stubs/`，改为直接链接 A 的实现。
