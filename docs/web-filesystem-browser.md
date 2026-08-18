# Web 文件系统浏览器

## 数据链路

```text
FileSystemBrowser.vue
        ↓ fs.refresh / fs.read
Host Bridge FsImageReader
        ↓ read-only file descriptor
QEMU 使用的同一个 fs.img
```

`BridgeServer` 构造时强制 `FsImageReader.imagePath` 与
`QemuManager.getFilesystemPath()` 完全一致。浏览器不保存一份可作为真值的目录树，
也不根据 Terminal 命令推断文件变化；每次点击刷新都重新读取磁盘镜像。

## 格式来源

Reader 运行时读取仓库当前的
`kernel/io/filesystem/fs_format.h`，从该头文件取得 magic、format version、block
size、root inode、文件名长度、直接块数量、journal 最大项数及三个磁盘结构大小。
随后按头文件冻结的小端结构布局解析：

- Block 1 的 `minirv_superblock`；
- inode table 中的 `minirv_disk_inode`；
- 目录数据中的 `minirv_dir_entry`；
- 12 个直接数据块和一个一级间接块。

超级块布局、区域连续关系、journal 大小、镜像容量、inode 编号、目录项和所有数据块
引用都会校验。不接受另一套 Web 专用格式。

## Journal 与只读保证

Host 只以 `open(path, "r")` 打开镜像。一次刷新执行以下稳定性检查：

1. 记录镜像 size 与纳秒 mtime；
2. 读取 journal header；
3. 抓取完整镜像；
4. 再读 journal header 和文件状态；
5. 仅当两次 journal header 全零、size/mtime 未变化时解析快照。

若 QEMU 正在写入、已写入 redo commit header，或读盘期间镜像发生变化，Reader
只返回 `fs.error: busy`。它不会重放、清除或修改 journal，也不会写 inode、bitmap
或数据块。单元测试使用只读权限镜像并逐字节比较读取前后内容，同时验证非零 journal
header 不会被清除。

## WebSocket 消息

- `fs.refresh` → `fs.snapshot`：超级块摘要和从根 inode 递归读取的真实目录树。
- `fs.read { inode }` → `fs.entry`：真实类型、大小、数据块及内容。
- `fs.error`：镜像繁忙或格式校验失败。

文本内容使用严格 UTF-8 校验；含 NUL、无效 UTF-8 或非文本控制字符的文件完整使用
Base64 表示，避免修改 ELF 等二进制内容。
