# MiniRV-OS Web 可视化前端规划

## 状态

- 当前状态：延期，尚未实施。
- 本文仅记录设计，不表示 `web/` 或 `demo-server/` 已经存在。
- 在 `AGENTS.md`、`docs/ARCHITECTURE.md` 和 `docs/ROADMAP.md` 解除当前阶段的前端禁令之前，不开始编码。
- 实施时不得修改内核功能来伪造或迎合前端数据。

## 目标

为 MiniRV-OS 建立可视化 Dashboard，后续通过 Host Bridge 接收 QEMU UART
输出和结构化内核事件。

第一阶段只搭建工程结构、空状态页面和通信骨架，不实现真实操作系统数据，
不伪造进程、内存、文件系统或系统调用状态。

## 总体架构

```text
QEMU UART
    │
    │ 后续接入
    ▼
demo-server (Node.js + TypeScript)
    │
    │ WebSocket / typed JSON events
    ▼
web/src/websocket
    │
    ▼
Vue 3 Dashboard components
```

前端技术栈：

- Vue 3
- TypeScript
- Vite
- Vue Router
- 原生 CSS Grid
- 浏览器 WebSocket API

初始阶段不引入 Pinia、UI 组件库或图表库。只有出现明确的共享状态和可视化需求
后再评估依赖。

## 计划目录

```text
web/
├── .env.example
├── index.html
├── package.json
├── tsconfig.json
├── tsconfig.app.json
├── tsconfig.node.json
├── vite.config.ts
└── src/
    ├── main.ts
    ├── App.vue
    ├── styles/
    │   └── main.css
    ├── components/
    │   ├── SystemStatus.vue
    │   ├── Terminal.vue
    │   ├── BootTimeline.vue
    │   ├── ProcessMonitor.vue
    │   ├── FileExplorer.vue
    │   └── SyscallTracer.vue
    ├── views/
    │   └── DashboardView.vue
    ├── router/
    │   └── index.ts
    ├── websocket/
    │   └── websocket.ts
    └── types/
        ├── system.ts
        ├── process.ts
        ├── filesystem.ts
        ├── syscall.ts
        ├── boot.ts
        └── events.ts

demo-server/
├── package.json
├── tsconfig.json
└── src/
    └── index.ts
```

## Dashboard 布局

```text
┌─────────────────────────────────────────┐
│ System Status                           │
├───────────────────────────┬─────────────┤
│ Terminal                  │ BootTimeline│
├─────────────┬─────────────┼─────────────┤
│ Processes   │ Filesystem  │ Syscalls    │
└─────────────┴─────────────┴─────────────┘
```

宽屏使用 CSS Grid；窄屏自动调整为单列。布局不依赖第三方组件库。

## 组件职责

### SystemStatus

- 显示 Dashboard 标题和 WebSocket 连接状态。
- 预留系统运行状态、架构和启动时间位置。
- 未接入数据时只显示连接状态和空状态，不显示虚构数值。

### Terminal

- 后续显示原始 UART 文本。
- 预留终端输入区域。
- 初始阶段只显示等待 UART 数据，不发送伪命令。

### BootTimeline

- 后续展示 `BootEvent`。
- 表示 UART、VirtIO、文件系统等真实启动阶段。
- 未收到事件时保持空时间线，不预先标记模块成功。

### ProcessMonitor

- 后续展示 `ProcessInfo[]`。
- 未接入时显示空状态。
- 不构造 PID、调度状态或 CPU 使用率示例。

### FileExplorer

- 后续展示 `FileNode` 层级。
- 未接入时显示空状态。
- 不伪造根目录、设备文件或目录内容。

### SyscallTracer

- 后续展示 `SyscallEvent[]`。
- 未接入时显示空状态。
- 不生成模拟系统调用。

## WebSocket Client 规划

连接地址通过 Vite 环境变量配置：

```env
VITE_WS_URL=ws://localhost:8080
```

仓库只提交 `.env.example`，不提交开发者本地 `.env`。

计划接口：

```ts
connect(): void
send(data: string | object): boolean
close(): void
onMessage(handler: MessageHandler): Unsubscribe
onStateChange(handler: StateHandler): Unsubscribe
```

行为要求：

- 服务端不存在时页面仍可加载。
- 显示 `WebSocket disconnected`。
- 未连接时 `send()` 返回 `false`。
- 初始阶段不无限自动重连。
- 不根据不完整消息自动生成系统状态。

## 类型规划

只定义接口，不实例化假数据：

```ts
interface ProcessInfo
interface MemoryInfo
interface FileNode
interface SyscallEvent
interface BootEvent
interface SystemInfo
```

WebSocket 事件计划使用可辨识联合类型：

```ts
type KernelEvent =
  | { type: "boot"; payload: BootEvent }
  | { type: "process"; payload: ProcessInfo }
  | { type: "filesystem"; payload: FileNode }
  | { type: "syscall"; payload: SyscallEvent }
  | { type: "terminal"; payload: string };
```

正式接入时需要增加运行时消息校验，不能只依赖 TypeScript 静态类型。

## Host Bridge 骨架规划

技术栈：

- Node.js
- TypeScript
- `ws`
- `tsx`（开发运行）

初始阶段只实现：

- 在可配置端口启动 WebSocket server。
- 记录 server listening。
- 记录 client connected/disconnected。
- 正确处理 SIGINT 和 SIGTERM。
- 不主动发送假内核数据。
- 不连接 QEMU，不解析 UART。

计划命令：

```bash
npm install
npm run dev
npm run build
npm start
```

## 后续 QEMU UART 接入

建议的数据通路：

```text
Node child_process.spawn(qemu-system-riscv64)
    │
    ▼
QEMU stdout/stderr line buffer
    │
    ├── 普通 UART 文本 ──▶ terminal event
    │
    └── @@EVENT JSON ──▶ runtime validation
                           │
                           ▼
                     WebSocket broadcast
                           │
                           ▼
                     Vue event dispatcher
```

结构化事件建议采用显式前缀：

```text
@@EVENT {"type":"boot","payload":{...}}
```

Host Bridge 只解析带前缀且通过运行时校验的 JSON。普通日志原样转发到终端，
不得从自然语言日志推断进程、内存或文件系统状态。

未来终端输入反向链路：

```text
Vue Terminal
    ↓ WebSocket terminal-input
demo-server
    ↓ QEMU stdin
Console / UART
```

## 计划运行方式

前端：

```bash
cd web
npm install
npm run dev
npm run build
```

服务端：

```bash
cd demo-server
npm install
npm run dev
npm run build
```

可选的根 Makefile 转发：

```bash
make web-dev
make web-build
make demo-server-dev
make demo-server-build
```

具体 npm/Vite/Node 构建逻辑必须保留在各自子目录中，根 Makefile 只负责转发。

## 第一阶段验收标准

解除限制并实施后，至少验证：

1. `web/` 支持 `npm install`、`npm run dev` 和 `npm run build`。
2. Dashboard 显示六个组件区域。
3. 所有组件使用空状态，不展示伪造内核数据。
4. WebSocket client 接口存在，服务端缺失时页面不阻塞。
5. `demo-server/` 能启动 WebSocket server 并记录连接生命周期。
6. 前端与 server 的 TypeScript 构建均通过。
7. README 明确说明当前数据接入状态和启动方式。

## 实施前置条件

开始编码前需要：

1. 更新 `AGENTS.md`，解除 `web/`、`demo-server/` 和 Host Bridge 禁令。
2. 同步更新 `docs/ARCHITECTURE.md`、`docs/ROADMAP.md` 和 `docs/ROLE_B.md`
   中的当前阶段说明。
3. 确认 Node.js 与 npm 的最低支持版本。
4. 确认前端与 Host Bridge 的分支和目录负责人。
5. 确认第一版只做通信骨架，不接入 QEMU。
