# mkfs

- 模块负责人：B
- 当前状态：已支持用户程序镜像
- 实现分支：`feat/b-user-image`

## 模块职责

- 实现文件系统镜像制作工具。
- 将用户程序和初始目录结构打包进 MiniRV-OS 文件系统镜像。

## 模块不负责什么

- 不实现内核文件系统运行时代码。
- 不实现块设备驱动。
- 不实现用户态 Shell。

## 对外提供哪些接口

- 磁盘格式由 `kernel/io/filesystem/fs_format.h` 定义。
- 提供 `make mkfs` 和 `make fs-image` 宿主侧命令。

## 依赖 A 的哪些接口

- 不直接依赖 A 内核接口。

## 验收标准

- 能生成包含 Superblock、inode 区、bitmap 和根目录的镜像。
- 工具输出格式必须与 B 的文件系统磁盘布局一致。
- Host 测试能够解析并验证生成的镜像。
- 不生成前端或 Host Bridge 项目。

用户程序使用 `/target=host-file` 参数安装到根目录，例如：

```sh
build/mkfs fs.img 4096 /init=build/user/init.elf /sh=build/user/sh.elf
```

普通文件支持 12 个直接块和 1 个一级间接块。工具会同步写入 inode、
根目录项和 bitmap，并拒绝重复名称、非法目标、空间不足和过大文件。
