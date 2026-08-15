# Week 4 A/B 最终测试报告

测试日期：2026-08-15

分支：`chore/shared-interface-directory-enumeration`

状态：工作树未提交，未推送，未合并，未创建标签。

## 环境

- WSL2 Linux 6.6.87.2，x86_64
- `riscv64-unknown-elf-gcc` 13.2.0
- QEMU 8.2.2
- Python 3.12.3
- QEMU machine `virt`，内存 128 MiB，CPU 数分别为 1 和 4

## 回归命令

每轮依次执行：

```text
make check-contracts
make kernel
make fs-image
make test-core
make test-b
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

## 三轮结果

| 轮次 | contracts/kernel/fs-image | test-core | test-b | CPUS=1 | CPUS=4 |
| --- | --- | --- | --- | --- | --- |
| final-1 | PASS | PASS | PASS | PASS | PASS |
| final-2 | PASS | PASS | PASS | PASS | PASS |
| final-3 | PASS | PASS | PASS | PASS | PASS |

生产文件为 `boot/build/minirv-boot.elf` 和 4 MiB 的 `fs.img`；`nm -u` 输出为空。
完整轮次日志位于 `boot/build/regression-final-{1,2,3}.log`，UART 日志按轮次和
CPU 数保存在 `boot/build/system-*-round-final-*-cpus-*.log`。

## 整机与生命周期覆盖

每个单核/四核用例均从真实生产 ELF 和 `fs.img` 启动，看到 `MiniRV-OS shell`
和 `$`，并逐条执行和检查：

```text
echo hello
mkdir demo
echo persistent > demo/a.txt
cat demo/a.txt
ls demo
echo pipe-test | cat
rm demo/a.txt
```

每条命令均验证预期输出、退出后的提示符，以及无 panic、异常 Trap、死锁和超时。
随后执行 `echo stress-000` 到 `echo stress-099`，100 次均恢复提示符。

持久化测试复制一次 `fs.img`，第一次启动写入并读取 `persist.txt`，停止 QEMU 后
用同一个临时镜像第二次启动，再次读取到完全一致的
`persistent-across-reboot`。

生命周期由整机行为与已有模块测试共同覆盖：fork 的 fd/cwd 继承、exec 保留 I/O
上下文、exit/wait 回收、pipe EOF/EPIPE、dup 共享顺序偏移、文件表和 fd 耗尽后
恢复。Host 文件对象测试 224 项、进程 I/O 测试 91 项通过。当前没有生产资源统计
接口，因此没有新增 `sysinfo`；以已有回收断言和 100 次稳定运行判断无明显泄漏。

## 本阶段修复

- 写回缓存未在正常文件生命周期结束时落盘，导致 QEMU 重启后新文件消失：在可写
  inode 最后关闭及成功目录变更后同步缓存。
- WSL 的 Windows PowerShell 无法直接找到 Linux binutils/QEMU：增加透明工具桥接，
  并为强停 fail-stop 代理留出清理窗口。
- User Trap 迁移测试的发布屏障位于标志写入之后，RVWMO 下偶发读到旧阶段：仅修正
  测试同步顺序；修复后专项连续 5 次通过。

首次持久化失败日志与中途回归失败日志均保留在 `boot/build/`，修复后的最终三轮
从第 1 轮重新计数。

## 已知限制与冻结判断

- 文件系统无日志，不保证断电/崩溃一致性。
- 没有生产资源统计接口；长期资源曲线未量化。
- Web、Host Bridge、`sysinfo`、`trace` 和新调度算法未实现，且不属于本阶段。

就 Week 4 的 Shell、进程、I/O、持久化及单核/四核验收范围而言，可以提交人工
复核并冻结为 `week4-baseline`；冻结、提交和标签仍须人工确认。
