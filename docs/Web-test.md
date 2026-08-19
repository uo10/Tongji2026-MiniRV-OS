# MiniRV-OS Web 最终答辩演示

本文给出一条稳定的 4～6 分钟演示流程。演示只使用真实生产 ELF、真实 QEMU UART
和同一个真实 `fs.img`，不使用 mock data，也不通过浏览器直接修改镜像。

## 数据真实性

```text
Browser
    ↕ WebSocket
Host Bridge
    ↕ stdin/stdout
QEMU
    ↕ UART
MiniRV-OS
```

Web 页面不是操作系统模拟器。Terminal 是 `/sh` 的真实 UART；System Status、Boot
Timeline、Process Monitor 和 Syscall Trace 来自内核只读事件；File System Browser
只读解析该 QEMU 使用的同一个 `fs.img`。命令仍沿
`/init → /sh → fork/exec → syscall → FS` 执行。

## 演示前准备

先确保没有另一个 QEMU 正在占用仓库的 `fs.img`。在项目根目录构建一份干净镜像，
这样 `demo` 目录一定由本次演示中的真实 Shell 创建：

```sh
make check-contracts
make kernel
make fs-image
npm test --prefix demo-server
npm run build --prefix demo-server
npm run build --prefix web
```

打开两个终端，分别启动 Host Bridge 和页面：

```sh
npm run dev --prefix demo-server
```

```sh
npm run dev --prefix web -- --host 127.0.0.1
```

浏览器打开 `http://127.0.0.1:5173`。此时页面应显示 Host Bridge 已连接、QEMU 尚未
启动。不要同时运行 `make qemu`，因为 Host Bridge 自己管理演示所用的 QEMU。

## 4～6 分钟演示脚本

### 0:00～0:45：启动与 Boot Timeline

1. 简要指出六个区域以及页面顶部的连接/QEMU 状态。
2. 点击 **Start**。
3. 观察 QEMU 状态从 `starting` 到 `running`，同时 Boot Timeline 按真实初始化事件
   点亮 Boot、Memory、VM、Process、Interrupt/Trap、Filesystem、First User、Shell。
4. 等待 Terminal 出现 `MiniRV-OS shell` 和 `$ `。强调这不是预制动画：阶段只有在
   内核或 `/sh` 到达对应位置后才点亮。

### 0:45～1:35：真实 Shell、进程与系统状态

在 Web Terminal 输入：

```sh
echo hello
```

确认 Terminal 返回 `hello`。指出浏览器输入经过 WebSocket 写入 QEMU stdin，再由
UART/Console 交给 `/sh`；`echo` 是镜像中的真实外部程序，因此会走 fork/exec/wait。

观察 System Status 的 tick 持续来自内核，CPU、总页数、空闲页数、已用页数和进程
数量保持真实一致。再观察 Process Monitor 的 PID、PPID、STATE、HART 快照变化。
系统没有 `ps` 用户程序，因此演示真实 process snapshot，不输入或伪造 `ps` 命令。

### 1:35～3:15：创建文件并查看真实 inode

依次输入，每条命令都等待 `$ ` 再继续：

```sh
mkdir demo
echo persistent > demo/a.txt
cat demo/a.txt
ls demo
```

应分别看到 `cat` 输出 `persistent`，`ls` 输出 `a.txt`。点击 File System Browser 的
**Refresh**，展开 `/demo` 并选择 `a.txt`，现场展示：

- 路径 `/demo/a.txt`；
- 真实 inode number、type、size；
- 真实 data block；
- 内容 `persistent`。

说明刷新不是根据刚才输入过的命令猜测目录，而是 Host Bridge 此刻只读解析 QEMU
正在使用的 `fs.img`；若 journal/镜像正处于不稳定状态，页面会明确报 busy，稍后再
手动刷新即可。

### 3:15～4:10：系统调用跟踪

查看 Syscall Trace，指出刚才真实命令产生的 `fork`、`exec`、`open/create`、
`write/read`、`close`、`wait` 和 `exit`。可再输入：

```sh
echo pipe-test | cat
```

观察 `pipe`、`dup` 以及两侧进程的真实调用。trace 的 PID、返回值和 tick 都来自
真实 `syscall_dispatch()` 路径，Host Bridge 只按当前 ABI ID 映射名称。

### 4:10～5:20：重启与持久化证明

1. 点击 **Restart**，观察旧运行态清空、QEMU 重新启动、Boot Timeline 重新点亮。
2. 等待新的 `MiniRV-OS shell` 和 `$ `。
3. 输入：

```sh
cat demo/a.txt
```

4. 确认仍输出 `persistent`。
5. 再次刷新 File System Browser，确认 `/demo/a.txt`、inode 元数据和内容仍来自同一
   `fs.img`。这同时证明 Shell 写入、VirtIO、redo journal/文件系统与重启持久化链路。

### 5:20～5:50：总结

用一句话收束：页面只把真实 OS 运行过程可靠展示出来；关闭浏览器或断开 WebSocket
不会替代或改变 MiniRV-OS，重新连接后页面会请求当前 QEMU 状态和新的只读镜像快照。

## 演示异常处理

- WebSocket 断线：等待页面自动重连；连接恢复后确认 QEMU 状态和六区域当前数据，
  Terminal 旧历史不会被伪造回放。
- QEMU 异常退出：页面显示 `exited` 以及真实 exit code/signal，不隐藏 stderr；点击
  Start 可创建新实例。
- 文件系统显示 busy：说明只读检查撞上镜像变化窗口，等待 Shell `$ ` 后再次刷新。
- 端口占用：检查 `8080`（Host Bridge）和 `5173`（Vite），不要启动第二个 Bridge。
- 重新准备演示：先停止 Host Bridge 管理的 QEMU，再执行 `make fs-image`；重建镜像会
  清除上一次演示数据，因此只能在演示开始前执行。
