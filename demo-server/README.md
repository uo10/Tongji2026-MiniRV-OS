# MiniRV-OS Host Bridge

The bridge owns one real QEMU child process and exposes its standard input/output
through `ws://127.0.0.1:8080/ws`. It does not parse Shell commands or implement
any MiniRV-OS behavior. Framed `@@EVENT` records are validated and routed as
boot, system, process snapshot, and syscall trace messages; all other UART
bytes remain terminal output. Syscall names use the current MiniRV-OS ABI IDs,
and trace history is bounded to 256 real events.

`fs.refresh` and `fs.read` use a read-only `FsImageReader` attached to the exact
filesystem path passed to QEMU. The reader loads constants from the repository's
current `kernel/io/filesystem/fs_format.h`, validates the superblock, and parses
real inodes, directory entries, direct blocks, and the single-indirect block.
It never replays or clears the redo journal; an unstable or committed image is
reported as busy so the browser can retry later.

```sh
make kernel fs-image
cd demo-server
npm install
npm run dev
```

Optional environment variables are `HOST`, `PORT`, `QEMU`, `KERNEL_ELF`,
`FS_IMAGE`, `CPUS`, and `MEMORY`. Defaults match `make qemu CPUS=1`.

Run `npm test` for protocol/argument checks and, from a freshly rebuilt image,
`npm run test:integration` for the real WebSocket-to-QEMU Shell test. The test
uses an isolated copy of the production image, with QEMU and the Reader sharing
that exact path, so an existing demo session is not modified or stopped.
