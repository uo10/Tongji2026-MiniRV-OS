# 用户运行时、镜像与 Shell 使用说明

## 构建

构建无 libc 用户运行时、`init`、Shell 和基础命令：

```sh
make user
```

生成包含全部用户程序的 `fs.img`：

```sh
make fs-image
```

用户 ELF 位于 `build/user/`，镜像中的路径为 `/init`、`/sh`、`/echo`、
`/cat`、`/mkdir` 和 `/rm`。

## 聚焦测试

```sh
ASAN_OPTIONS=detect_leaks=0 make test-user-runtime
ASAN_OPTIONS=detect_leaks=0 make test-user-shell-parser
make test-mkfs
```

检查 ELF：

```sh
riscv64-unknown-elf-readelf -h build/user/sh.elf
riscv64-unknown-elf-readelf -l build/user/sh.elf
riscv64-unknown-elf-nm -u build/user/sh.elf
riscv64-unknown-elf-objdump -d build/user/sh.elf
```

应看到 ELF64、小端、RISC-V、入口 `0x10000`，不应出现未解析符号；
系统调用入口应把编号放入 `a7` 并执行 `ecall`。

## Shell 操作

待 A 完成用户态加载链路后，系统从 `/init` 启动并显示 `$ `：

```sh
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

Shell 支持内建 `cd/exit/help`、最多四级管道、输入重定向 `<` 和截断式
输出重定向 `>`。不支持引号、变量、通配符、后台任务、`>>`、`ls` 或
`pwd`。`exit` 后 `/init` 会重新启动 Shell。

## A/B 联调前置条件

A 必须实现真实用户 Trap、系统调用分发、`fork/exec/wait/exit`、ELF64
`PT_LOAD`、BSS 清零、`argc/argv` 用户栈、16 字节栈对齐和首进程 `/init`。
B 不提供生产假实现。A 未完成这些条件时，只能验证 ELF、解析器和镜像，
不能视为真实交互 Shell 已运行。

本阶段按审批只执行聚焦测试，第二阶段全量与正式 QEMU 用户态验收暂缓。
