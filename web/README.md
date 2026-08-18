# MiniRV-OS Web Terminal

Vue renders an xterm.js terminal and forwards its `onData` events unchanged to
the Host Bridge. It never reads or writes `fs.img` and contains no Shell command
implementation. SystemStatus, BootTimeline, ProcessMonitor, and SyscallTrace
consume only validated events emitted by the running MiniRV-OS image. The
process table shows only PID, PPID, STATE, and HART; the syscall view keeps the
latest 120 real dispatch events.

The six regions share one typed WebSocket event dispatcher. Every initial
connection and reconnect requests current Host/QEMU state and a fresh read-only
filesystem snapshot; stopped or exited QEMU instances do not leave stale
process, syscall, system, or boot state on the page.

FileSystemBrowser reads no browser-side directory model. Its manual refresh asks
the Host Bridge for a new read-only snapshot of QEMU's actual `fs.img`; selecting
an entry reads that inode again and shows its real type, size, data blocks, and
UTF-8 or Base64 content.

```sh
cd web
npm install
npm run dev
```

Open `http://127.0.0.1:5173`. The default bridge URL is
`ws://<browser-host>:8080/ws`; override it with `VITE_BRIDGE_URL` when needed.
