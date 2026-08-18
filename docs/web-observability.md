# Web Observability 事件契约

## UART 帧

生产内核和 `/sh` 只通过现有 UART 输出观测事件。为避免无换行的 Shell 提示符与
事件粘连，也避免浏览器键盘输入伪装内核事件，UART 使用 ASCII Record Separator
(`0x1e`) 和 Unit Separator (`0x1f`) 包裹事件：

```text
0x1e @@EVENT {JSON} 0x1f
```

其中可读载荷保持统一的 `@@EVENT {JSON}` 格式。Console 输入路径不会接收这两个
控制字符。Host Bridge 仅解析完整且字段校验通过的帧；损坏、未知或不完整的帧原样
转发到 Terminal，不静默丢弃。

## 启动事件

```json
{"type":"boot","stage":"memory"}
```

生产启动的真实发布顺序为：

1. `boot`：UART 与 klog 已初始化。
2. `memory`：`memory_system_init()` 已成功返回。
3. `vm`：`vm_system_init()` 已成功返回。
4. `process`：`process_system_init()` 已成功返回。
5. `interrupt_trap`：Interrupt、Trap、syscall 与用户 Trap 初始化均已成功。
6. `filesystem`：生产文件系统 early 初始化已成功。
7. `first_user`：真实 PID 1 已创建并发布给调度器。
8. `shell`：生产 `/sh` 已进入 `main()`。

这里保留当前内核真实顺序；事件不得用于推进或选择初始化步骤。

## 系统状态事件

```json
{
  "type": "system",
  "cpus": 1,
  "ticks": 200,
  "processes": 2,
  "total_pages": 32768,
  "free_pages": 31900,
  "used_pages": 868
}
```

字段来源：

- `cpus`：实际置位的 `boot_hart_online[]` 数量。
- `ticks`：hart 0 的真实 `interrupt_timer_ticks(0)`。
- `processes`：进程表容量减去真实 `PROCESS_UNUSED` 项数。
- `total_pages`、`free_pages`：现有物理内存分配器统计接口。
- `used_pages`：内核以 `total_pages - free_pages` 计算。

状态事件仅在 hart 0 调度器空闲、被真实中断唤醒后检查，每累计 100 个真实 tick
发布一次。它不在 Trap 内输出，不创建统计进程，不改变调度选择。前端内存使用率只
以 `used_pages / total_pages` 计算，不使用页面运行时间或 Host 估算。

## 进程快照事件

```json
{
  "type": "process_snapshot",
  "tick": 200,
  "processes": [
    {"pid": 1, "ppid": 0, "state": "SLEEPING", "hart": null},
    {"pid": 3, "ppid": 1, "state": "RUNNING", "hart": 0}
  ]
}
```

快照与系统状态按相同的真实 tick 周期发布。内核逐项持有现有 process lock 时复制
`PID`、`PPID`、`STATE` 和 `HART`，释放全部锁后才输出 UART。首版只发布稳定且可
展示的 `RUNNABLE`、`RUNNING`、`SLEEPING`、`ZOMBIE` 状态；只有真实
`RUNNING` 进程携带 hart，其余为 `null`。它不新增 `ps` 或 `sysinfo` syscall，
也不读取或暴露进程私有结构给 Host。

## 系统调用事件

返回的 syscall 发布完成事件：

```json
{"type":"syscall","phase":"complete","pid":3,"id":7,"ret":4,"tick":126}
```

`exit` 不会返回，成功 `exec` 会切换用户镜像，因此这两个调用另发真实入口事件：

```json
{"type":"syscall","phase":"enter","pid":3,"id":2,"tick":126}
```

观测回调在真实 `syscall_dispatch()` 已选定 handler 后记录；完成记录在 handler
返回且原有 context 校验、返回值写回完成后生成。回调不改变 syscall ID、handler、
参数或返回值，也不直接轮询 UART。记录进入固定 256 项的环形观测缓冲，在系统空闲
且至少 10 个真实 tick 没有新 syscall 后，由 hart 0 每次最多输出 64 项，避免事件
夹断 Shell 输出或造成 UART 洪泛。当前只跟踪 ABI 中真实注册、适合展示的进程和文件
syscall；Host Bridge 根据 `user/include/syscall_ids.h` 的当前 ID 映射名称，并把页面
历史限制在固定长度，避免长时间会话无限占用 Host/浏览器内存。
