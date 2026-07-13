# kernel/core/memory

- 模块负责人：A
- 当前状态：未实现
- 后续建议分支：`feat/a-memory`

## 模块职责

- 实现物理页分配器和释放逻辑。
- 统计物理内存总页数和空闲页数。
- 为内核其他模块提供页级内存资源。

## 模块不负责什么

- 不实现磁盘块缓存或文件系统缓存。
- 不实现用户态库的内存分配器。
- 不访问 B 的设备和文件系统私有结构。

## 对外提供哪些接口

- `memory_system_init`
- `page_alloc`
- `page_free`
- `memory_total_pages`
- `memory_free_pages`
- `address_space_create`
- `address_space_destroy`

## 依赖 B 的哪些接口

- 正常内存初始化不依赖 B。
- 内存统计日志如需输出，只能通过 A 的日志模块间接调用 `uart_put_char`。

## 验收标准

- 本阶段仅定义接口和职责。
- 后续实现不得依赖宿主 libc。
- B 只能通过 `kernel/include/api/core/memory.h` 使用页分配能力。

