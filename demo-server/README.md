# MiniRV-OS Host Bridge

The bridge owns one real QEMU child process and exposes its standard input/output
through `ws://127.0.0.1:8080/ws`. It does not parse Shell commands or implement
any MiniRV-OS behavior.

```sh
make kernel fs-image
cd demo-server
npm install
npm run dev
```

Optional environment variables are `HOST`, `PORT`, `QEMU`, `KERNEL_ELF`,
`FS_IMAGE`, `CPUS`, and `MEMORY`. Defaults match `make qemu CPUS=1`.

Run `npm test` for protocol/argument checks and, from a freshly rebuilt image,
`npm run test:integration` for the real WebSocket-to-QEMU Shell test.
