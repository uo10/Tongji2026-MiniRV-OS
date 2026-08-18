# 六区域 Web 页面整合

最终页面保持六个教学区域：System Status、Terminal、Boot Timeline、Process
Monitor、File System Browser 和 Syscall Trace。桌面布局突出 Terminal，系统状态与
启动阶段位于其左侧，进程/syscall 与磁盘视图位于下方；窄屏严格按六区域编号顺序
纵向排列。页面不使用动画生成状态，所有内容仍来自已经验证的生产链路。

## 统一事件分发

`BridgeSocket` 内部只有一个 WebSocket 和一个 typed `BridgeEventDispatcher`。服务端
消息按照以下 channel 分发：

- `terminal`：真实 UART 普通字节；
- `boot`：真实启动阶段；
- `system`：真实 tick、CPU、进程数和页面统计；
- `process`：真实 process table snapshot；
- `syscall`：真实 syscall dispatch 事件；
- `qemu`：stopped/starting/running/stopping/exited；
- `filesystem`：同一 `fs.img` 的只读 snapshot、inode detail 或 busy/error；
- `error`：Host Bridge/QEMU 请求错误；
- `connection`：WebSocket 在线、断线和重连次数。

组件只订阅自己的数据 channel，并在需要时额外订阅 `qemu` 和 `connection` 来清除
失效状态。QEMU stderr、异常退出码、signal 和 Bridge 错误会显示在 Terminal 或页面
顶部，不会被状态面板吞掉。

## 页面刷新与重连

WebSocket 每次打开（包括浏览器刷新和自动重连）都会发送 `state.refresh`。Host
Bridge 返回当时的 QEMU 状态、当前运行实例的 boot/system/process/syscall 缓存，
并现场重新只读扫描 `fs.img`。Terminal 历史不会伪造或重放。

当 QEMU 进入 starting、stopped 或 exited 时，Host 会清除上一运行实例的
boot/system/process/syscall 缓存。因而 stopped 状态下刷新页面只会得到真实 QEMU
状态和当前磁盘快照，不会继续显示上一轮进程或 syscall。restart 会先清空六区域的
易失状态，再由新一轮真实事件重新填充。

真实 QEMU 集成测试从当前生产 `fs.img` 创建隔离副本，并强制测试 QEMU 与 Reader
使用该同一路径。这样可以验证创建文件、页面式重新连接、restart 后持久化和 stopped
状态清理，同时不污染或争抢开发者可能正在运行的 QEMU 会话。
