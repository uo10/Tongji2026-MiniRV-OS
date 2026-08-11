# user

- 模块负责人：B
- 当前状态：运行时、init、Shell 与基础命令已实现
- 实现分支：`feat/b-user-runtime`、`feat/b-user-shell`

## 模块职责

- 实现用户态启动代码。
- 实现用户态系统调用封装和基础库。
- 实现 `init`、Shell 以及基础命令。
- 将用户程序打包进文件系统镜像。

## 模块不负责什么

- 不实现内核 Trap、调度器或页表。
- 不包含内核私有头文件。
- 不访问内核私有结构。

## 对外提供哪些接口

- 本阶段只创建 `user/include` ABI 头文件。
- 后续用户态库对程序提供系统调用封装。

## 依赖 A 的哪些接口

- 用户程序通过系统调用 ABI 间接依赖 A 的 Trap 与系统调用分发。

## 依赖 B 的哪些接口

- 用户程序通过文件系统镜像和文件类系统调用依赖 B 的存储与文件系统。

## 当前运行时

- `_start` 接收 `a0=argc`、`a1=argv`，调用 `main` 后进入 `exit`。
- 系统调用号使用 `a7`，参数使用 `a0-a5`，返回值使用 `a0`。
- 提供文件、进程、字符串和最小输出接口，不提供宿主 libc、堆或动态链接。
- `make -C user runtime` 生成 `build/user/libminirv.a` 和静态链接检查 ELF。

## 用户程序

- `/init`：循环启动并回收 `/sh`。
- `/sh`：支持内建 `cd/exit/help`、最多四级管道以及 `<`、`>` 重定向。
- `/echo`、`/cat`、`/mkdir`、`/rm`：最小外部命令。
- 不支持引号、变量、通配符、后台任务、追加重定向、`ls` 或 `pwd`。

执行 `make -C user programs` 构建全部用户 ELF。完整运行依赖 A 提供真实的
用户态 Trap、`fork/exec/wait/exit`、ELF 加载和首进程 `/init`。
