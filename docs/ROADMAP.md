# 路线图

## 当前公共准备阶段

- 在 `main` 建立最小仓库文件。
- 在 `chore/shared-kernel-contracts` 建立 A/B 目录边界、公共接口和契约检查。
- 不实现任何具体内核模块。
- 不创建前端项目。

## 公共准备合并后

- A 的第一个分支：`feat/a-boot`
- B 的第一个分支：`feat/b-uart`

## 第二周文件系统阶段

- `chore/shared-interface-week2-filesystem-scope`
- `chore/shared-interface-sync-lock-storage`
- `feat/b-filesystem-inode`
- `feat/b-filesystem-directory`
- `feat/b-filesystem-path`
- `chore/shared-interface-file-syscall-abi`
- `feat/b-process-io`
- `feat/b-file-syscalls`
- `feat/b-user-runtime`
- `feat/b-user-image`
- `feat/b-user-shell`

本阶段不实现文件系统日志或崩溃恢复，不创建前端。

## A 后续建议分支

- `feat/a-boot`
- `feat/a-memory`
- `feat/a-vm`
- `feat/a-sync`
- `feat/a-interrupt`
- `feat/a-trap`
- `feat/a-syscall-core`
- `feat/a-process`
- `feat/a-scheduler`

## B 后续建议分支

- `feat/b-uart`
- `feat/b-console`
- `feat/b-block-device`
- `feat/b-buffer-cache`
- `feat/b-filesystem`
- `feat/b-fs-journal`
- `feat/b-process-io`
- `feat/b-file-syscalls`
- `feat/b-user-runtime`
- `feat/b-user-shell`

## 尚未实现模块

- 启动与体系结构
- 物理内存与虚拟内存
- 同步与中断基础
- Trap 与系统调用核心
- 进程与调度
- 内核日志
- 文件系统 inode、目录、路径解析与日志
- 进程 I/O 上下文
- 文件类系统调用
- A 侧正式用户态加载与运行链路仍待完成；B 侧用户运行时、镜像、Shell 与命令已实现
