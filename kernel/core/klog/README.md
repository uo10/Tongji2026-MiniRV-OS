# kernel/core/klog

- 模块负责人：A
- 当前状态：内核格式化日志、日志级别、启动日志和 panic 已实现
- 当前分支：`feat/a-klog`

## 模块职责

- 在 `uart_init_early` 之后建立内核日志状态。
- 提供 DEBUG、INFO、WARN 和 ERROR 四个日志级别。
- 在 freestanding 环境中完成字符、字符串、整数、十六进制、指针和百分号格式化。
- 串行化多 hart 普通日志，保证每次日志调用形成完整的一行。
- 提供不依赖普通日志锁的 `panic` 输出和停机路径。
- 为启动阶段的核心服务、I/O 服务和首个用户进程发布提供状态日志。

## 模块不负责什么

- 不初始化 UART，不直接访问 UART MMIO 寄存器。
- 不实现控制台输入、用户缓冲区复制或用户态日志库。
- 不替代各核心模块内部已有的局部 fail-stop 检查。
- 不向 B 暴露 A 私有日志状态或锁。

## 实现文件

- `klog.c`：日志状态、格式化、级别过滤、UART 输出和 panic 仲裁。
- `klog_internal.h`：只供 A 的启动和核心模块使用的私有接口。
- `tests/klog_smoke.c`：真实 UART、多 hart 日志与 panic 场景。
- `tests/run_klog_tests.ps1`：生产符号、串口内容、正反向和 fail-stop 检查。

## A 私有接口

- `klog_system_init(minimum_level)`：由 hart 0 在 UART 早期初始化后调用一次。
- `klog_set_level(minimum_level)`：原子更新最低输出级别。
- `klog_get_level()`：读取当前最低输出级别。
- `klog_log(level, format, ...)`：按级别输出一行格式化日志。
- `klog_vlog(level, format, arguments)`：供 A 私有包装函数转发 `va_list`。
- `panic(format, ...)`：输出一次 panic 诊断并永久停止，不返回。

本模块不修改 `kernel/include/api`，以上接口不属于 A/B 公共契约。

## 格式化约定

- `%c`：字符。
- `%s`：以空字符结尾的内核字符串；空指针输出 `(null)`。
- `%d`、`%i`：有符号十进制整数。
- `%u`：无符号十进制整数。
- `%x`、`%X`：小写或大写十六进制整数。
- `%p`：固定 16 位十六进制 RV64 指针，带 `0x` 前缀。
- `%%`：百分号。
- 整数支持 `l`、`ll` 长度以及十进制字段宽度和前导零。

每次 `klog_log` 自动添加 `[LEVEL] ` 前缀和行结束符，调用方不需要在格式字符串末尾添加换行。

## 依赖 B 的接口

- `uart_put_char`
- 启动流程保证在 `klog_system_init` 前已经调用 `uart_init_early`。

日志模块只包含 `kernel/include/api/io/console.h`，不包含或访问 `kernel/io` 私有文件。

## 锁和并发约定

- 普通日志通过一个 A 私有自旋锁串行化，持锁期间不分配内存、不睡眠。
- `klog_log`、`klog_vlog`、级别读写要求调用方不持有其他自旋锁，且中断禁用嵌套深度为零。
- 日志锁会保存调用前的中断使能状态，输出完成后恢复。
- 日志级别检查与一整行 UART 输出位于同一日志锁临界区。
- `panic` 不获取日志锁，也不读取普通日志初始化状态，可以在持有任意自旋锁时调用。
- 多 hart 同时 panic 时，通过原子仲裁只允许第一个 hart 输出诊断；所有参与 hart 都关闭中断并永久停机。

## 返回与错误语义

- 普通日志和级别操作成功后返回，不产生资源所有权转移。
- 低于最低级别的日志被完整丢弃，不执行 UART 输出。
- 非法级别、重复初始化、非 hart 0 初始化、初始化前写入和非法锁上下文进入 panic。
- `panic` 不返回，输出格式为 `[PANIC] hart=<id> <reason>`。

## 测试与验收标准

- 生产 ELF 必须包含全部 klog 符号并通过 B 的公共 `uart_put_char` 闭合链接。
- 格式化必须覆盖字符、字符串、正负整数、十六进制、指针、长整数、宽度和百分号。
- INFO 级别过滤时，DEBUG/INFO 以下内容不得到达 UART，WARN/ERROR 必须保留。
- 4 hart 并发输出的每一行必须完整且只出现一次，不得字符级交错。
- 故障注入镜像必须被反向测试判定为失败。
- 重复初始化、非法级别和初始化前写入必须输出 panic 后保持 fail-stop。
- 持有自旋锁时调用 `panic` 必须仍能输出原因，且不得死锁在普通日志锁上。
- 完整 A 回归、公共头文件检查和 A/B 生产链接检查不得回归。

运行：

```powershell
make -C boot test-klog
```
