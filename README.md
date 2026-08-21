# MiniRV-OS

MiniRV-OS 是一个从零实现的简化 RISC-V 教学操作系统，只参考 xv6 的设计思想，
不导入 xv6 完整源码。

当前 A/B 运行时已经形成真实生产链路：A 提供启动、内存、Sv39、同步、中断、
Trap、syscall、进程、`fork/exec/exit/wait` 和多核调度；B 提供 UART、Console、
VirtIO、Buffer Cache、文件系统、进程 I/O、文件类 syscall、用户运行时、Shell、
用户程序和 `fs.img`。系统可从生产 ELF 启动 PID 1，执行
`/init → fork → /sh`，并通过真实 syscall 完成外部命令、管道和重定向。

当前 Shell 提供 `help`、`cd` 和 `exit` 内建命令，以及镜像中的 `/echo`、
`/cat`、`/mkdir`、`/rm`、`/ls`。`echo` 不是 Shell 内建命令。

## 构建与运行

```text
make check-contracts
make kernel
make fs-image
make check-integration
make qemu CPUS=1
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

- 生产内核：`boot/build/minirv-boot.elf`
- 文件系统镜像：`fs.img`
- 默认 QEMU 配置：`virt`、`128M`、单核、VirtIO block、UART 控制台

## 回归

```text
make test-core
make test-b
make test-system-integration CPUS=1
make test-system-integration CPUS=4
```

Week 4 基线已完成三轮完整回归。在 `feat/b-fs-journal` 上，文件系统格式 v2
进一步加入固定容量物理块级 redo journal；单核和四核整机已验证普通重启持久化、
已提交事务的启动重放和日志头清理。详情见 `docs/TEST_REPORT.md`。

当前日志实现仍以 QEMU 同步 VirtIO 请求的完成顺序为保证边界，尚未提供真实硬件
flush/barrier；Web 与 Host Bridge 不属于本阶段。

## Web 可视化

上一段保留的是 `feat/b-fs-journal` 基线的阶段边界；当前 `feat/b-Web_server` 在该
生产基线之上增加独立展示层。

`demo-server/` 提供 Node.js + TypeScript Host Bridge，`web/` 提供 Vue 3、Vite 和
xterm.js 六区域页面。

### 运行环境要求

本项目的 MiniRV-OS 构建、QEMU 运行、整机测试和 Web 端到端测试均在 **WSL2**
环境中完成。推荐在 Windows 的 WSL2 Linux 发行版内执行本文全部命令，不要混用
Windows 侧的 Node.js、QEMU 或 RISC-V 工具链路径；Windows 浏览器通常可直接通过
WSL2 的 localhost 转发访问 Web 页面。

| 环境或工具 | 要求 | 当前已验证环境 |
| --- | --- | --- |
| WSL | WSL2 Linux 环境 | Linux `6.6.87.2-microsoft-standard-WSL2` |
| Node.js | Vite 7 要求 `^20.19.0` 或 `>=22.12.0` | Node.js `26.1.0` |
| npm | 使用对应 Node.js 发行版附带的 npm | npm `11.13.0` |
| RISC-V 工具链 | 提供 `riscv64-unknown-elf-gcc`、`nm`、`readelf` | GCC `13.2.0` |
| QEMU | 提供 `qemu-system-riscv64`，支持 `virt` 和 VirtIO block | QEMU `8.2.2` |
| 其他构建工具 | GNU Make、宿主 C 编译器和 Python 3 | WSL2 Ubuntu 工具链 |
| 浏览器 | 支持 WebSocket 的现代 Chrome、Edge 或 Firefox | Windows 浏览器访问 WSL2 localhost |

Host Bridge 默认使用 `127.0.0.1:8080`，Vite 默认使用 `127.0.0.1:5173`；启动前需
确保这两个端口未被占用。首次运行或依赖发生变化后，分别安装 Host Bridge 和前端
依赖：

```text
npm install --prefix demo-server
npm install --prefix web
```

### 启动方式

所有命令均在 WSL2 内的项目根目录执行：

```text
make kernel fs-image
npm run dev --prefix demo-server
npm run dev --prefix web -- --host 127.0.0.1
```

浏览器访问 `http://127.0.0.1:5173` 后，可启动、停止或重启真实 QEMU，并查看
System Status、Terminal、Boot Timeline、Process Monitor、File System Browser 和
Syscall Trace。完整答辩流程见 `docs/Web-test.md`。

```text
Browser
    ↕ WebSocket
Host Bridge
    ↕ stdin/stdout
QEMU
    ↕ UART
MiniRV-OS
```

Web 页面不是操作系统模拟器。所有终端、进程、内存、系统调用和文件系统信息均来自
真实运行的 MiniRV-OS/QEMU 或该 QEMU 使用的真实 `fs.img`；前端和 Host Bridge
不实现 Shell 命令或操作系统语义。
