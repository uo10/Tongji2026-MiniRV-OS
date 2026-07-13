# kernel/io 开发规则

本目录由成员 B 负责。

允许实现：
UART、控制台、块设备、缓冲区、文件系统、
进程 I/O 上下文和文件类系统调用。

禁止实现：
启动、页表、进程调度、Trap 和系统调用分发器。

需要内存、进程、同步或用户复制功能时，
只能调用 `kernel/include/api/core` 中的接口。

不得包含 `kernel/core` 下的私有头文件。
不得定义或访问 `struct process`、`struct address_space` 等 A 私有结构的内部字段。

