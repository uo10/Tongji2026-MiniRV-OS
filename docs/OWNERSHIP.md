# 资源所有权约定

## 地址空间

- `address_space_create` 成功后，调用方获得地址空间所有权。
- `address_space_destroy` 释放地址空间，调用后不得继续使用指针。
- B 不直接持有地址空间长期引用，只通过 A 提供的当前进程接口临时获取。

## 物理页

- `page_alloc` 成功后，调用方获得整页所有权。
- `page_free` 只能释放仍由调用方独占的页。
- DMA、缓冲区缓存和文件系统若需要页，必须通过公共接口申请并记录归还路径。

## 用户地址

- B 的控制台、文件系统和系统调用不得直接解引用用户虚拟地址。
- 读取用户缓冲区必须使用 `copy_from_user` 或 `syscall_get_string`。
- 写入用户缓冲区必须使用 `copy_to_user`。

## 进程 I/O 上下文

- A 的 PCB 只保存 `struct process_io *io`。
- `struct process_io` 的内部结构完全由 B 定义。
- `process_io_create` 成功后，A 保存不透明指针。
- `process_io_clone` 成功后，子进程获得独立 I/O 上下文，内部文件和目录引用由 B 管理。
- `process_io_destroy` 由 A 在 `exit` 或创建失败回滚时调用，B 负责关闭全部文件并释放当前目录。

## 文件引用

- `struct vfs_file` 是 B 管理的不透明打开文件对象，A 不得访问其字段。
- `process_io_install_file` 成功后，I/O 上下文接管传入的文件引用。
- `process_io_install_file` 失败时，调用者仍然持有文件引用。
- `process_io_acquire_file` 返回一个新的文件引用，调用者使用结束后必须释放。
- `vfs_open_kernel` 成功后返回一个新文件引用，A 必须调用 `vfs_close_kernel`。
- `dup` 和 `process_io_clone` 增加同一打开文件对象的引用，因此共享文件偏移。
- 两次独立 `open` 返回不同打开文件对象，文件偏移互不影响。

## 公共文件

以下文件只能通过 `chore/shared-interface-功能名称` 形式的独立分支修改，并需要 A、B 双方评审：

- `kernel/include/base/*`
- `kernel/include/api/*`
- `user/include/*`
- `docs/INTERFACES.md`
- `docs/INTEGRATION.md`
- `docs/OWNERSHIP.md`
- `docs/LOCKING.md`
- `Makefile`
- `AGENTS.md`

## 用户程序映像

- B 的构建系统拥有用户 ELF 构建产物，产物只写入 `build/user/`。
- mkfs 只读取用户 ELF 并复制其字节，不解释或修改 ELF 内容。
- A 的 `exec` 通过 `vfs_open_kernel/vfs_read_at/vfs_close_kernel` 临时读取 ELF；
  A 不长期持有 `vfs_file`，B 不持有用户地址空间。
- 用户 `argv` 字符串和指针数组由 A 复制到新地址空间；成功替换地址空间后，
  旧用户指针全部失效。
