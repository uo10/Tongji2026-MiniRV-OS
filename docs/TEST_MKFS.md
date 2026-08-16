# mkfs 与文件系统磁盘格式测试

本文说明 MiniRV-OS 第一版磁盘格式、mkfs 构建方式和 Host 端验证范围。
当前格式版本为 1，磁盘中的多字节整数使用小端编码。默认 `make fs-image`
会构建并安装用户程序；底层文件系统测试使用 `make fs-image-empty`。

## 1. 文件系统磁盘布局

默认镜像包含 4096 个块，每块 1024 字节，总大小为 4194304 字节。

| 区域 | 块号 | 块数 | 内容 |
| --- | ---: | ---: | --- |
| 保留块 | 0 | 1 | 保留，不存放文件系统对象 |
| Superblock | 1 | 1 | 魔数、格式版本和各区域位置 |
| inode 区 | 2–14 | 13 | 200 个 64 字节磁盘 inode |
| bitmap 区 | 15 | 1 | 每一位对应一个绝对磁盘块号 |
| 数据区 | 16–4095 | 4080 | 根目录首先占用块 16 |

inode 0 保留，inode 1 是根 inode。根 inode 的第一个直接块为块 16，
其中最初包含两个 32 字节目录项：`.` 和 `..`，二者都指向 inode 1。

默认 bitmap 中块 0–29 标记为占用，块 30–4095 标记为空闲。
同一个 bitmap 块能够表示的 4096–8191 号块位于镜像之外，因此也标记为
占用，防止运行时分配器越过镜像末尾。

Superblock 的实际字段值如下：

```text
magic          = 0x4d525646
format_version = 2
total_blocks   = 4096
block_size     = 1024
inode_count    = 200
inode_start    = 2
inode_blocks   = 13
bitmap_start   = 15
bitmap_blocks  = 1
journal_start  = 16
journal_blocks = 13
data_start     = 29
data_blocks    = 4067
```

## 2. 测试文件结构

```text
kernel/io/filesystem/fs_format.h  磁盘格式、常量和编译期布局检查
mkfs/Makefile                     mkfs 编译和镜像生成规则
mkfs/mkfs.c                       镜像制作工具
tests/host/Makefile               Host 测试入口
tests/host/test_mkfs.c            镜像生成、读取和断言
docs/TEST_MKFS.md                 本文档
build/mkfs                        生成的 Host 工具（已忽略）
fs.img                            默认生成的镜像（已忽略）
```

## 3. 如何编译 mkfs

从仓库根目录执行：

```sh
make mkfs
```

顶层 Makefile 只转发到 `mkfs/Makefile`，最终生成 `build/mkfs`。
也可以直接执行：

```sh
make -C mkfs all
```

## 4. 如何生成 fs.img

生成默认的 4096 块镜像：

```sh
make fs-image
```

默认镜像包含 `/init`、`/sh`、`/echo`、`/cat`、`/mkdir` 和 `/rm`。
只生成根目录为空的底层测试镜像：

```sh
make fs-image-empty
```

指定块数或输出路径：

```sh
make fs-image FS_TOTAL_BLOCKS=8193 FS_IMAGE=../custom.img
```

当命令从顶层转发时，`FS_IMAGE` 会在 `mkfs/` 工作目录下解释；默认值
`../fs.img` 指向仓库根目录。也可以直接调用工具：

```sh
./build/mkfs fs.img 4096
```

`fs-image` 是强制重新生成目标，每次都会截断并重建镜像，不会因为已有
`fs.img` 而跳过。

## 5. 如何运行测试

只运行 mkfs Host 测试：

```sh
make test-mkfs SANITIZE=0
```

在支持 AddressSanitizer 和 UndefinedBehaviorSanitizer 的 Host 环境中也可以执行：

```sh
make test-mkfs
```

运行仓库全部当前测试：

```sh
make test-all SANITIZE=0
```

`SANITIZE=0` 用于未安装 ASan/UBSan 运行库的宿主环境；严格警告和全部功能断言仍然启用。
Windows 构建会以二进制模式读写镜像和用户文件，并保留 `/name=host-path` 参数不被 MSYS 路径转换。

## 6. 每个测试覆盖的内容

`tests/host/test_mkfs.c` 执行真实的 `build/mkfs`，不替换文件操作，也不使用
固定返回值的假实现。

| 测试 | 覆盖内容 |
| --- | --- |
| `mkfs creates the default image` | 默认镜像大小、Superblock 全部布局字段 |
| `inode region and root directory` | inode 区寻址、未使用 inode、根 inode、`.`、`..` |
| `bitmap allocation and out-of-image tail` | 元数据/根块占用、数据块空闲、尾部无效位保留 |
| `mkfs rejects invalid arguments` | 缺失参数、0、非数字、超过 u32、元数据空间不足、最小合法镜像 |
| `mkfs repeatedly truncates and regenerates an image` | 4096/8193 块布局变化、同一路径截断和重复生成 |
| `mkfs installs root ELF files with direct and indirect blocks` | 用户文件目录项、inode、直接块、一级间接块、逐字节内容和 bitmap |

## 7. 示例输出

生成镜像：

```text
MiniRV-OS filesystem image created
  magic          : 0x4d525646
  format version : 1
  total blocks   : 4096
  block size     : 1024
  inode count    : 200
  inode start    : 2
  inode blocks   : 13
  bitmap start   : 15
  bitmap blocks  : 1
  data start     : 16
  data blocks    : 4080
```

Host 测试：

```text
./test-mkfs ../../build/mkfs

=== 13454 passed, 0 failed ===
```

## 8. 当前已验证内容

- Host 端磁盘格式的结构大小、关键字段偏移和小端约定；
- Superblock 魔数、版本、块数和区域字段；
- inode 区起点、块数、每块 inode 数量及 inode 编号寻址；
- bitmap 的已用块、空闲块和镜像外尾部位；
- 根 inode 类型、链接数、大小和第一个直接块；
- 根目录中的 `.` 和 `..`，且二者均指向根 inode；
- 默认及非默认块数对应的实际镜像大小；
- mkfs 缺失参数、非法数字、越界数字和过小镜像的错误处理；
- 对同一输出路径多次生成、扩大、缩小和截断镜像；
- `make mkfs`、`make fs-image` 和顶层到子目录的构建转发；
- 格式头可以通过现有 C11 合约编译环境。

## 9. 当前尚未验证内容

- 内核文件系统挂载和运行时读取；
- VirtIO 块设备和 Buffer Cache 对 `fs.img` 的实际访问；
- QEMU 中由内核解析 Superblock、inode、bitmap 和目录项；
- 子目录和设备文件的 Host 侧预打包；
- 一级间接块；
- 真实硬件 cache flush/barrier 和完整 fsck；日志格式与 QEMU 恢复由独立 journal 测试覆盖；
- 大端 Host；当前 mkfs 会明确拒绝大端宿主机；
- 接近最大 u32 块数时超大稀疏镜像的实际生成，当前只验证了计算和输入边界；
- A 的完整 boot、kernel/core 与文件系统镜像的最终内核链接和启动。
