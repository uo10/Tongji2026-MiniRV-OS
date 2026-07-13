# kernel/core 开发规则

本目录由成员 A 负责。

允许实现：
启动、内存、虚拟内存、同步、中断、Trap、
系统调用分发、进程、调度和内核日志。

禁止实现：
UART、控制台、块设备、缓冲区、文件系统、
文件系统调用、Shell 和前端。

需要存储或控制台功能时，只能调用
`kernel/include/api/io` 中的接口。

不得包含 `kernel/io` 下的私有头文件。
不得定义或访问 `struct process_io`、`struct file`、inode 等 B 私有结构的内部字段。

