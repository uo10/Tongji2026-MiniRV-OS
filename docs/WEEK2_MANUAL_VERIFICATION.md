# 第二阶段人工核验说明

## 1. 环境

确认下列程序可用：

```sh
riscv64-unknown-elf-gcc --version
qemu-system-riscv64 --version
python3 --version
```

在仓库根目录确认当前代码：

```sh
git status --short --branch
git log -5 --oneline
```

## 2. 干净构建

```sh
make clean
make check-contracts check-storage user mkfs fs-image
```

检查六个用户程序和镜像：

```sh
make test-user-artifacts
```

预期最后显示：

```text
[PASS] six user ELF files are valid and match fs.img exactly
```

## 3. Host 全回归

```sh
ASAN_OPTIONS=detect_leaks=0 make test-all
ASAN_OPTIONS=detect_leaks=0 make test-user-runtime test-user-shell-parser
```

要求所有测试为 0 failed，且没有 ASan/UBSan 报告。

## 4. QEMU 第一阶段设备验证

```sh
make -C tests/qemu test
make -C tests/qemu test-block-device
```

预期看到：

```text
[io-test] pass
[block-test] pass
```

块测试必须使用 `fs-image-empty`；含用户程序的默认 `fs.img` 已占用多个数据块，
不能用于断言首数据块空闲的底层分配测试。

## 5. QEMU 文件系统验证

```sh
make -C tests/integration test
```

必须同时出现：

```text
[PASS] stage1_integration
[PASS] stage1_standard_runner
[PASS] bitmap_enospc
[PASS] bitmap_persistence
=== Stage 1 integration tests passed ===
```

## 6. 稳定性复核

将第 2～5 节连续执行三轮。任一轮失败都不能用后续成功覆盖，应保存首次失败
输出，建立最小复现，再从干净构建重新开始。

## 7. A 完成后的正式 Shell 核验

当前仓库尚无正式 `make qemu` 内核。A 完成后先生成用户镜像并启动：

```sh
make fs-image
make kernel
make qemu
```

看到 `MiniRV-OS shell` 和 `$ ` 后依次输入：

```sh
help
echo hello
echo hello > note
cat note
echo pipeline | cat
mkdir work
cd work
echo data > file
cat < file
rm file
cd /
rm work
```

预期：输出内容一致、相对路径生效、管道无挂起、空目录可以删除。

压力核验：

- 连续执行 100 次 `echo test | cat`，确认不耗尽 fd 或进程表；
- 连续执行 100 次创建、读取和删除文件；
- 验证 `cat|cat|cat|cat`；第五级管道应明确报错；
- 验证超长命令、参数过多、`&`、`;` 和引号得到明确错误；
- 创建 `note` 后终止 QEMU并重启，`cat note` 应读回原内容。

若无法出现用户 Shell，不应修改 B 私有结构绕过，应按 A 集成需求逐项检查。
