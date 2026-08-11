# 第二阶段综合验收报告

## 结论

- 第一阶段 UART、Console、VirtIO、Buffer Cache、Superblock、Bitmap：通过。
- 第二阶段 inode、目录、路径、文件对象、process I/O、文件系统调用：通过。
- 用户运行时、六个 RISC-V ELF、mkfs 用户镜像和 Shell 解析/静态调用链：通过。
- QEMU 标准文件系统、空间耗尽和双启动持久化：连续三轮通过。
- 正式 `/init → /sh → 用户命令`：`BLOCKED_BY_A`，不是 B 侧测试失败。

当前仓库的 `boot/` 与 `kernel/core/` 只有 README 和公共声明，没有正式
启动、页表、Trap、系统调用核心、进程、调度和 ELF exec 实现。验收过程没有
用固定返回值桩冒充真实用户态通过。

## 基线与环境

- 验收基线：`67f935e chore: integrate user programs into filesystem image`
- 验收分支：`chore/shared-interface-week2-acceptance`
- Host GCC：13.3.0
- RISC-V GCC：13.2.0
- QEMU：8.2.2
- Python：3.12.3

## 测试结果

| 层次 | 覆盖 | 结果 |
| --- | --- | --- |
| 公共契约 | base/core/io/user ABI 头文件 C11 编译 | PASS |
| 干净构建 | kernel/io freestanding、用户运行时、六个 ELF、mkfs、fs.img | PASS |
| 第一阶段 Host | Console 57、UART 6、usercopy 12、cache 64、bitmap 40 | PASS |
| 第二阶段 Host | inode 179、目录 539、路径 180、文件对象 224、process I/O 91、文件系统调用 77 | PASS |
| 用户 Host | 运行时 13、Shell 解析器 24 | PASS |
| mkfs Host | 格式、直接/间接块、逐字节内容、bitmap，共 13454 条断言 | PASS |
| 用户制品 | ELF64/小端/RISC-V/入口、无未解析符号、系统调用符号、镜像逐字节一致 | PASS |
| QEMU Console | 输入、退格、回车和输出 | PASS ×3 |
| QEMU VirtIO | 容量、块读写、cache、superblock、bitmap | PASS ×3 |
| QEMU 文件系统 | inode、目录、路径、file、pipe、process I/O、11 个文件调用 | PASS ×3 |
| QEMU 耗尽 | 小镜像 bitmap `ENOSPC` | PASS ×3 |
| QEMU 持久化 | 同一临时镜像两次启动读回 | PASS ×3 |
| 正式用户态 | Trap、调度、fork/exec/wait/exit、真实 Shell | BLOCKED_BY_A |

Host I/O/文件系统共 1469 条断言；加用户测试后为 1506 条，均在
ASan/UBSan 下通过。mkfs 另有 13454 条断言。

## 多轮自检记录

1. 第 0 轮确认工具齐全，但 A 侧生产实现缺失。
2. 第 1 轮从空 `build/` 干净构建成功，Host 全回归成功。
3. 第 1 轮 QEMU 块测试首次在 `bitmap-alloc` 失败：底层测试误用已安装
   用户程序的默认镜像，旧断言仍要求 `data_start+1` 空闲。
4. 将 `tests/qemu/Makefile` 的块测试镜像改为 `fs-image-empty` 后，失败点
   复测通过。该问题属于测试隔离错误，不是 VirtIO 或 bitmap 实现错误。
5. 随后执行三次完整可执行范围循环，全部连续通过。

## 新增验收能力

`tests/acceptance/verify_user_artifacts.py` 会：

- 检查六个 ELF 的架构、端序、入口和 `PT_LOAD`；
- 拒绝任何未解析符号；
- 检查 init/Shell/命令所需的运行时系统调用符号；
- 解析 fs.img 的 Superblock、根目录、inode、直接/间接块和 bitmap；
- 将镜像内六个程序与 `build/user/*.elf` 逐字节比较。

## 最终判定

B 负责的第一、第二阶段代码达到当前可独立验证的验收要求，且连续三轮稳定。
整机用户态闭环暂不能标记为 PASS；待 A 完成
`docs/WEEK2_A_INTEGRATION_REQUIREMENTS.md` 后，必须继续正式 Shell 验收。
