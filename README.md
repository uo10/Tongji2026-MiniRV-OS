# MiniRV-OS

MiniRV-OS 是一个从零实现的简化 RISC-V 教学操作系统。项目参考 xv6 的模块划分与
设计思想，但不导入或复制 xv6 的完整源码。系统运行在 QEMU `virt` 平台上，覆盖从
RISC-V 启动、内存与进程管理，到文件系统、用户 Shell 和 Web 可视化的完整链路。

## 项目特点

- **真实启动链路**：从 Machine Mode 进入 Supervisor Mode，完成内核初始化并启动
  PID 1、`/init` 与 `/sh`。
- **内核核心机制**：物理页分配、Sv39 虚拟内存、Trap、系统调用、多核调度、时钟
  抢占和进程生命周期管理。
- **设备与存储**：UART/Console、VirtIO block、Buffer Cache、inode/目录/路径解析、
  文件类系统调用和物理块级 redo journal。
- **用户态闭环**：支持 `fork/exec/wait/exit`、管道、重定向以及基础用户程序。
- **真实 Web 观测**：浏览器经 Host Bridge 连接同一个 QEMU 实例，展示终端、启动
  时间线、进程、文件系统和系统调用事件，不在前端模拟操作系统状态。

## 总体架构

```text
Browser (Vue 3 + xterm.js)
            ↕ WebSocket
Host Bridge (Node.js + TypeScript)
            ↕ stdin / stdout
QEMU RISC-V virt
            ↕ UART / VirtIO
MiniRV-OS
  ├─ Boot / Memory / VM
  ├─ Trap / Syscall / Interrupt
  ├─ Process / Scheduler
  ├─ File System / redo journal
  └─ /init → /sh → user programs
```

生产路径保持为：

```text
/init → /sh → fork/exec → syscall → inode/Buffer Cache → VirtIO → fs.img
```

## 已实现模块

| 分类 | 主要内容 |
| --- | --- |
| 启动与体系结构 | RISC-V 入口、启动栈、BSS 清零、M/S Mode 切换、CSR、链接脚本、多 hart 启动 |
| 内存管理 | 物理页分配、Sv39 页表、用户地址空间、用户复制、地址空间克隆 |
| 中断与同步 | 自旋锁、睡眠锁、中断嵌套、时钟中断、PLIC、sleep/wakeup |
| 进程与调度 | PCB、上下文切换、多核调度、抢占、fork/exec/exit/wait/kill、孤儿回收 |
| 系统调用 | 用户 Trap、参数读取、分发表、进程类与文件类系统调用 |
| 设备与文件系统 | UART、Console、VirtIO、Buffer Cache、inode、目录、VFS、redo journal |
| 用户空间 | freestanding 运行时、init、Shell、echo/cat/ls/mkdir/rm、管道与重定向 |
| 展示层 | QEMU Host Bridge、WebSocket、Web Terminal、系统状态与只读观测面板 |

Shell 内建命令为 `help`、`cd` 和 `exit`；镜像中的外部程序包括 `/echo`、`/cat`、
`/mkdir`、`/rm` 和 `/ls`。`echo` 会真实执行 `fork/exec/wait`，不是 Shell 内建命令。

## 运行环境

项目的内核构建、QEMU 运行、整机测试和 Web 端到端测试均在 **WSL2 Ubuntu** 中
完成。推荐在 WSL2 内执行本文命令，不要混用 Windows 侧的 Node.js、QEMU 或
RISC-V 工具链路径。Windows 浏览器可以通过 localhost 转发访问 Web 页面。

| 工具 | 要求 | 已验证版本 |
| --- | --- | --- |
| Node.js | `^20.19.0` 或 `>=22.12.0` | `22.23.2` |
| npm | 与 Node.js 配套 | `10.9.8` |
| RISC-V GCC | 提供 `riscv64-unknown-elf-gcc`、`nm`、`readelf` | GCC `13.2.0` |
| QEMU | `qemu-system-riscv64`，支持 `virt` 和 VirtIO block | `8.2.2` |
| 其他 | GNU Make、宿主 C 编译器、Python 3 | WSL2 Ubuntu 工具链 |

首次运行 Web 展示前安装依赖：

```sh
npm ci --prefix demo-server
npm ci --prefix web
```

如果 WSL 中同时安装了多个 Node.js 版本，请先通过 `node --version` 确认当前版本满足
要求；使用 nvm 时可执行 `nvm use 22`。

## 快速开始

在 WSL2 中进入项目根目录，检查公共接口并构建内核与文件系统镜像：

```sh
make check-contracts
make kernel fs-image
```

直接进入 QEMU 串口控制台：

```sh
make qemu CPUS=1
```

主要产物：

- 内核 ELF：`boot/build/minirv-boot.elf`
- 文件系统镜像：`fs.img`
- 默认机器：QEMU `virt`、128 MiB、UART 控制台、VirtIO block

## Web 可视化

先完成 `make kernel fs-image`，再打开两个 WSL2 终端：

```sh
npm run dev --prefix demo-server
```

```sh
npm run dev --prefix web -- --host 127.0.0.1
```

浏览器访问 <http://127.0.0.1:5173>。Host Bridge 默认监听 `127.0.0.1:8080`。
页面启动后由 **Start / Stop / Restart** 管理真实 QEMU，因此不要同时运行
`make qemu`。

Web 页面提供：

- System Status
- Terminal
- Boot Timeline
- Process Monitor
- File System Browser
- Syscall Trace

完整的 4～6 分钟演示步骤见 [Web 答辩测试说明](docs/Web-test.md)。

## 测试

运行公共接口、Host 单元测试和模块回归：

```sh
make test-all
```

运行单核与四核真实 QEMU 整机测试：

```sh
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

验证 Host Bridge 和 Web 构建：

```sh
npm test --prefix demo-server
npm run build --prefix demo-server
npm run build --prefix web
```

需要真实 QEMU 的 Web 集成测试可运行：

```sh
npm run test:integration --prefix demo-server
```

测试范围和历史结果见 [整机测试报告](docs/TEST_REPORT.md)。

## 目录结构

```text
boot/                   RISC-V 启动与链接
kernel/core/            内存、Trap、进程、调度和内核日志
kernel/io/              UART、块设备、缓存、文件系统和文件系统调用
kernel/include/         A/B 公共类型与接口契约
user/                   用户运行时、Shell 和用户程序
mkfs/                   文件系统镜像制作工具
demo-server/            QEMU Host Bridge 与只读状态投影
web/                    Vue Web 展示界面
tests/                  Host 与 QEMU 测试
docs/                   架构、接口、集成和测试文档
```

## 文档与答辩材料

- [系统架构](docs/ARCHITECTURE.md)
- [公共接口](docs/INTERFACES.md)
- [A/B 集成流程](docs/INTEGRATION.md)
- [资源所有权](docs/OWNERSHIP.md)
- [锁与并发约定](docs/LOCKING.md)
- [Web 数据来源](docs/web-observability.md)
- [可编辑答辩 PPT](MiniRV-OS课程设计答辩.pptx)
- [答辩 PPT 的 PDF 版本](MiniRV-OS课程设计答辩.pdf)

## 当前边界

- MiniRV-OS 是课程教学系统，目标平台为 QEMU RISC-V `virt`，不以真实硬件兼容性
  为目标。
- redo journal 当前以 QEMU 同步 VirtIO 请求的完成顺序为保证边界，尚未实现真实
  硬件 flush/barrier。
- Web 和 Host Bridge 只采集、整理并展示真实事件；观测链路故障不会替代内核、
  Shell、系统调用或文件系统语义。

## 许可证

本项目使用 [MIT License](LICENSE)。
