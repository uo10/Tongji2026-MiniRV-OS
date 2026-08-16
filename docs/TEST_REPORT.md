# `feat/b-fs-journal` 测试报告

测试日期：2026-08-16

基线：已完成 Week 4 A/B 整机闭环的 `73ddb25`

分支：`feat/b-fs-journal`

状态：功能实现与回归已完成；未合并 `main`，未创建标签或 PR。

## 环境

- WSL2 Linux 6.6.87.2，x86_64
- `riscv64-unknown-elf-gcc` 13.2.0
- QEMU 8.2.2
- Python 3.12.3
- QEMU machine `virt`，128 MiB，CPU 数分别为 1 和 4

## 本阶段实现

- 文件系统格式升级到 v2，在 bitmap 与 data 区之间固定保留 13 个日志块。
- 实现单写者、最多 12 个 home block 的物理块级 redo journal。
- 提交顺序为 payload、带 CRC32 的提交头、home blocks、清空提交头。
- Buffer Cache 对活跃事务块执行 pin，禁止提交前淘汰或普通 flush 提前写回。
- create/truncate、mkdir、unlink 和普通文件写入接入事务边界。
- 文件系统启动时在 bitmap 初始化前验证并重放已提交事务；损坏日志返回 `EIO`。

日志只使用 B 私有接口，没有新增 syscall、用户 ABI 或 A/B 公共接口。

## 构建与静态检查

| 命令 | 结果 |
| --- | --- |
| `make check-contracts` | PASS |
| `make kernel` | PASS |
| `make fs-image` | PASS，格式 v2，journal 16..28，data 从 29 开始 |
| `riscv64-unknown-elf-nm -u boot/build/minirv-boot.elf` | PASS，无未解析符号 |
| `make check-integration` | PASS |

生产产物为 `boot/build/minirv-boot.elf` 和 4 MiB 的 `fs.img`。

## B 模块与日志测试

`ASAN_OPTIONS=detect_leaks=0 make test-b` 在允许本地 socket/QEMU 的环境中 PASS。
其中新增 Host journal 故障注入为 4181 项、0 失败，覆盖：

- 正常提交与 abort 回滚。
- 同一 home block 去重和 12 块容量边界。
- pin 阻止事务块提前 flush/淘汰。
- commit 前 payload 写失败。
- commit 头已落盘但 home 尚未安装。
- 部分 home 已安装但 commit 头尚未清除。
- header/payload CRC 损坏拒绝恢复。

原有 Console、UART、usercopy、Buffer Cache、bitmap、inode、directory、path、
file object、process I/O、file syscall、用户运行时、Shell parser、mkfs、Stage 1、
空间耗尽和 bitmap 重启持久化测试均通过。`make test-qemu-block-device` 也通过真实
Legacy VirtIO 读写和 v2 保留区布局检查。

## 生产整机测试

| 测试 | CPUS=1 | CPUS=4 |
| --- | --- | --- |
| Kernel -> `/init` -> `/sh` -> Shell | PASS | PASS |
| help、echo、目录、重定向、cat、ls、pipe、rm | PASS | PASS |
| 100 条连续命令与提示符恢复 | PASS | PASS |
| 同一 `fs.img` 两次启动持久化 | PASS | PASS |
| committed redo 启动重放 | PASS | PASS |
| 重放后 journal header 清零 | PASS | PASS |
| panic、异常 Trap、死锁或超时 | 未出现 | 未出现 |

对应命令：

```text
make test-system-integration CPUS=1 SYSTEM_TEST_TIMEOUT=30
make test-system-integration CPUS=4 SYSTEM_TEST_TIMEOUT=30
```

恢复测试使用生产 ELF 和临时复制的真实 `fs.img`，测试器只在磁盘日志区注入一个
CRC 正确的已提交 redo 事务；生产内核在正常挂载路径重放事务，Shell 随后通过真实
文件系统读取 `journal.txt`，关机后测试器验证提交头已经清零。生产代码没有测试钩子
或固定输出。

## A 核心回归说明

`make test-core` 在启动任何测试用例之前，停在既有的 WSL -> Windows PowerShell
工具桥接：Windows 侧调用 `riscv64-unknown-elf-readelf.cmd` 时发生 WSL/UNC 网络
路径转换错误。因此本次不能把该命令记录为 PASS，也没有为日志功能修改 A 的测试
脚本。日志分支对 A 目录和公共 ABI 均无改动；生产单核/四核整机对 Trap、进程、
fork/exec/wait、调度和 syscall 链路提供了实际回归覆盖。

## 已知限制

- 当前是固定容量、单写者 redo journal；单个事务最多 12 个不同磁盘块。
- 没有 group commit、后台 checkpoint、日志循环分配或完整 fsck。
- QEMU 同步 VirtIO 请求满足当前顺序验证；尚未实现真实硬件 flush/barrier 命令，
  因而不能声称覆盖所有物理设备掉电模型。
- WSL 的 A 测试 PowerShell 桥接仍需在可工作的 Windows/WSL 环境中补跑。
- Web、Host Bridge、`sysinfo`、`trace` 和新调度算法不属于本分支。

在上述限制下，文件系统日志的最小实现、启动恢复、单核/四核生产整机和 B 全回归
已经跑通；提交、推送、合并和标签仍须人工确认。
