import assert from "node:assert/strict";
import { copyFile, mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";

import WebSocket from "ws";

import { BridgeServer } from "../src/BridgeServer.js";
import { QemuManager } from "../src/qemu/QemuManager.js";
import type { ServerMessage } from "../src/protocol/messages.js";

const projectRoot = resolve(import.meta.dirname, "../..");
const isolatedRoot = await mkdtemp(join(tmpdir(), "minirv-web-e2e-"));
const isolatedImage = join(isolatedRoot, "fs.img");
await copyFile(resolve(projectRoot, "fs.img"), isolatedImage);
const bridge = new BridgeServer({
  host: "127.0.0.1",
  port: 0,
  qemu: new QemuManager({
    projectRoot,
    filesystemPath: isolatedImage,
    cpus: 1,
    memory: "128M",
  }),
});

let socket: WebSocket | undefined;
let output = "";
const messages: ServerMessage[] = [];
const waiters = new Set<() => void>();

function notify(): void {
  for (const waiter of waiters) waiter();
}

function observePrimarySocket(activeSocket: WebSocket): void {
  activeSocket.on("message", (raw) => {
    const message = JSON.parse(raw.toString()) as ServerMessage;
    messages.push(message);
    if (message.type === "terminal.output") output += message.data;
    notify();
  });
}

async function waitForOpen(activeSocket: WebSocket): Promise<void> {
  await new Promise<void>((resolveOpen, reject) => {
    activeSocket.once("open", resolveOpen);
    activeSocket.once("error", reject);
  });
}

async function closeSocket(activeSocket: WebSocket): Promise<void> {
  if (activeSocket.readyState === WebSocket.CLOSED) return;
  await new Promise<void>((resolveClose) => {
    activeSocket.once("close", resolveClose);
    activeSocket.close();
  });
}

async function waitUntil(predicate: () => boolean, description: string): Promise<void> {
  if (predicate()) return;
  await new Promise<void>((resolveWait, reject) => {
    const timeout = setTimeout(() => {
      waiters.delete(check);
      reject(new Error(`timed out waiting for ${description}\nUART output:\n${output}`));
    }, 20000);
    const check = (): void => {
      if (!predicate()) return;
      clearTimeout(timeout);
      waiters.delete(check);
      resolveWait();
    };
    waiters.add(check);
  });
}

async function runCommand(command: string, expected: string): Promise<void> {
  const offset = output.length;
  socket?.send(JSON.stringify({ type: "terminal.input", data: `${command}\r` }));
  await waitUntil(
    () => output.slice(offset).includes(expected) && output.slice(offset).endsWith("$ "),
    `real Shell result for ${command}`,
  );
  console.log(`${command}: PASS`);
}

function findPath(
  root: Extract<ServerMessage, { type: "fs.snapshot" }>["snapshot"]["root"],
  path: string,
): typeof root | undefined {
  if (root.path === path) return root;
  for (const child of root.children ?? []) {
    const found = findPath(child, path);
    if (found !== undefined) return found;
  }
  return undefined;
}

try {
  const port = await bridge.listen();
  assert.equal(bridge.fsReader.imagePath, bridge.qemu.getFilesystemPath());
  socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
  observePrimarySocket(socket);
  await waitForOpen(socket);

  socket.send(JSON.stringify({ type: "qemu.start" }));
  await waitUntil(
    () => messages.some((message) => message.type === "qemu.status" && message.status === "running"),
    "QEMU running state",
  );
  await waitUntil(() => output.includes("MiniRV-OS shell\r\n$ "), "MiniRV-OS Shell prompt");

  await runCommand("help", "builtins: cd exit help");
  await runCommand("echo hello", "\r\nhello\r\n");
  await runCommand("mkdir demo", "mkdir demo\r\n");
  await runCommand("echo persistent > demo/a.txt", "echo persistent > demo/a.txt\r\n");
  await runCommand("cat demo/a.txt", "\r\npersistent\r\n");
  await runCommand("ls demo", "a.txt");
  await runCommand("echo pipe-test | cat", "\r\npipe-test\r\n");
  await runCommand("rm demo/a.txt", "rm demo/a.txt\r\n");
  await runCommand("echo persistent > demo/a.txt", "echo persistent > demo/a.txt\r\n");

  const firstSnapshotCount = messages.filter((message) => message.type === "fs.snapshot").length;
  socket.send(JSON.stringify({ type: "fs.refresh" }));
  await waitUntil(
    () => messages.filter((message) => message.type === "fs.snapshot").length > firstSnapshotCount,
    "read-only fs.img snapshot",
  );
  const firstFsSnapshot = messages.filter((message) => message.type === "fs.snapshot").at(-1);
  assert.ok(firstFsSnapshot?.type === "fs.snapshot");
  const persistentFile = findPath(firstFsSnapshot.snapshot.root, "/demo/a.txt");
  assert.ok(persistentFile);
  socket.send(JSON.stringify({ type: "fs.read", inode: persistentFile.inode }));
  await waitUntil(
    () => messages.some((message) =>
      message.type === "fs.entry" && message.entry.inode === persistentFile.inode
      && message.entry.content === "persistent\n"),
    "real /demo/a.txt inode content",
  );
  assert.equal(firstFsSnapshot.snapshot.source, "fs.img");
  assert.ok(persistentFile.dataBlocks.length > 0);
  console.log(
    `Read-only ${firstFsSnapshot.snapshot.source} inode ${persistentFile.inode} `
    + `blocks ${persistentFile.dataBlocks.join(",")}: PASS`,
  );

  await waitUntil(
    () => messages.filter((message) => message.type === "system.status").length >= 2,
    "two real kernel system status events",
  );
  const stages = messages
    .filter((message) => message.type === "boot.stage")
    .map((message) => message.stage);
  assert.deepEqual(stages, [
    "boot",
    "memory",
    "vm",
    "process",
    "interrupt_trap",
    "filesystem",
    "first_user",
    "shell",
  ]);
  const systemStatuses = messages.filter((message) => message.type === "system.status");
  const firstStatus = systemStatuses[0];
  const lastStatus = systemStatuses.at(-1);
  assert.ok(firstStatus?.type === "system.status");
  assert.ok(lastStatus?.type === "system.status");
  assert.equal(firstStatus.cpus, 1);
  assert.ok(firstStatus.processes >= 2);
  assert.equal(firstStatus.usedPages, firstStatus.totalPages - firstStatus.freePages);
  assert.ok(lastStatus.ticks > firstStatus.ticks);

  const snapshots = messages.filter((message) => message.type === "process.snapshot");
  const latestSnapshot = snapshots.at(-1);
  assert.ok(latestSnapshot?.type === "process.snapshot");
  assert.ok(latestSnapshot.processes.some((process) => process.pid === 1 && process.ppid === 0));
  assert.ok(latestSnapshot.processes.every((process) =>
    ["RUNNABLE", "RUNNING", "SLEEPING", "ZOMBIE"].includes(process.state)
    && (process.state === "RUNNING" ? process.hart === 0 : process.hart === null),
  ));

  const requiredSyscalls = [
    "fork", "exec", "read", "write", "open", "close", "mkdir", "unlink",
    "wait", "exit", "pipe", "dup",
  ];
  await waitUntil(() => {
    const names = new Set(
      messages
        .filter((message) => message.type === "syscall.trace")
        .map((message) => message.name),
    );
    return requiredSyscalls.every((required) => names.has(required));
  }, "required real syscall events");
  const tracedNames = new Set(
    messages
      .filter((message) => message.type === "syscall.trace")
      .map((message) => message.name),
  );
  for (const required of requiredSyscalls) {
    assert.ok(tracedNames.has(required), `missing real ${required} syscall event`);
  }
  console.log(`Real process table snapshot at tick ${latestSnapshot.tick}: PASS`);
  console.log(`Real syscall trace (${[...tracedNames].sort().join(", ")}): PASS`);
  console.log("Boot timeline from real MiniRV-OS events: PASS");
  console.log(
    `Live kernel counters: ticks ${firstStatus.ticks} -> ${lastStatus.ticks}, `
    + `cpus ${lastStatus.cpus}, processes ${lastStatus.processes}, `
    + `pages ${lastStatus.usedPages} used / ${lastStatus.freePages} free `
    + `/ ${lastStatus.totalPages} total: PASS`,
  );

  const bulkOutputOffset = output.length;
  const bulkCommands = Array.from(
    { length: 80 },
    (_, index) => `echo web-bulk-${index.toString().padStart(2, "0")}`,
  );
  for (const command of bulkCommands) {
    const commandOffset = output.length;
    socket.send(JSON.stringify({ type: "terminal.input", data: `${command}\r` }));
    await waitUntil(
      () => output.slice(commandOffset).includes(`\r\n${command.slice(5)}\r\n`)
        && output.slice(commandOffset).endsWith("$ "),
      `bulk terminal result for ${command}`,
    );
  }
  const bulkOutput = output.slice(bulkOutputOffset);
  assert.ok((bulkOutput.match(/\$ /g) ?? []).length >= bulkCommands.length);
  for (const command of bulkCommands) assert.ok(bulkOutput.includes(command.slice(5)));
  console.log("Large terminal output (80 real Shell commands) over WebSocket: PASS");

  const refreshedMessages: ServerMessage[] = [];
  const refreshedSocket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
  refreshedSocket.on("message", (raw) => {
    refreshedMessages.push(JSON.parse(raw.toString()) as ServerMessage);
    notify();
  });
  await new Promise<void>((resolveOpen, reject) => {
    refreshedSocket.once("open", resolveOpen);
    refreshedSocket.once("error", reject);
  });
  refreshedSocket.send(JSON.stringify({ type: "state.refresh" }));
  await waitUntil(() =>
    refreshedMessages.some((message) => message.type === "qemu.status" && message.status === "running")
    && refreshedMessages.some((message) => message.type === "boot.stage" && message.stage === "shell")
    && refreshedMessages.some((message) => message.type === "system.status")
    && refreshedMessages.some((message) => message.type === "process.snapshot")
    && refreshedMessages.some((message) => message.type === "syscall.trace")
    && refreshedMessages.some((message) => message.type === "fs.snapshot"),
  "current state after page-style reconnect");
  assert.ok(!refreshedMessages.some((message) => message.type === "terminal.output"));
  refreshedSocket.close();
  console.log("Page refresh state replay from current Host/QEMU/fs.img state: PASS");

  await closeSocket(socket);
  const reconnectStatusCount = messages.filter(
    (message) => message.type === "qemu.status" && message.status === "running",
  ).length;
  socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
  observePrimarySocket(socket);
  await waitForOpen(socket);
  socket.send(JSON.stringify({ type: "state.refresh" }));
  await waitUntil(
    () => messages.filter(
      (message) => message.type === "qemu.status" && message.status === "running",
    ).length > reconnectStatusCount,
    "QEMU state after WebSocket reconnect",
  );
  await runCommand("echo reconnected", "\r\nreconnected\r\n");
  console.log("WebSocket disconnect/reconnect with continued real terminal I/O: PASS");

  const restartOutputOffset = output.length;
  const startingCount = messages.filter(
    (message) => message.type === "qemu.status" && message.status === "starting",
  ).length;
  socket.send(JSON.stringify({ type: "qemu.restart" }));
  await waitUntil(
    () => messages.filter(
      (message) => message.type === "qemu.status" && message.status === "starting",
    ).length > startingCount,
    "QEMU restart",
  );
  await waitUntil(
    () => output.slice(restartOutputOffset).includes("MiniRV-OS shell\r\n$ "),
    "Shell after same-image restart",
  );
  const rebootSnapshotCount = messages.filter((message) => message.type === "fs.snapshot").length;
  socket.send(JSON.stringify({ type: "fs.refresh" }));
  await waitUntil(
    () => messages.filter((message) => message.type === "fs.snapshot").length > rebootSnapshotCount,
    "fs.img snapshot after QEMU restart",
  );
  const rebootSnapshot = messages.filter((message) => message.type === "fs.snapshot").at(-1);
  assert.ok(rebootSnapshot?.type === "fs.snapshot");
  const rebootFile = findPath(rebootSnapshot.snapshot.root, "/demo/a.txt");
  assert.ok(rebootFile);
  socket.send(JSON.stringify({ type: "fs.read", inode: rebootFile.inode }));
  await waitUntil(
    () => messages.some((message) =>
      message.type === "fs.entry" && message.entry.inode === rebootFile.inode
      && message.entry.content === "persistent\n"),
    "persistent content after same-image restart",
  );
  console.log("Same QEMU fs.img retained /demo/a.txt after restart: PASS");

  const stoppedCount = messages.filter(
    (message) => message.type === "qemu.status" && message.status === "stopped",
  ).length;
  socket.send(JSON.stringify({ type: "qemu.stop" }));
  await waitUntil(
    () => messages.filter(
      (message) => message.type === "qemu.status" && message.status === "stopped",
    ).length > stoppedCount,
    "QEMU stopped state",
  );
  const stoppedMessages: ServerMessage[] = [];
  const stoppedSocket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
  stoppedSocket.on("message", (raw) => {
    stoppedMessages.push(JSON.parse(raw.toString()) as ServerMessage);
    notify();
  });
  await new Promise<void>((resolveOpen, reject) => {
    stoppedSocket.once("open", resolveOpen);
    stoppedSocket.once("error", reject);
  });
  stoppedSocket.send(JSON.stringify({ type: "state.refresh" }));
  await waitUntil(() =>
    stoppedMessages.some((message) => message.type === "qemu.status" && message.status === "stopped")
    && stoppedMessages.some((message) => message.type === "fs.snapshot"),
  "stopped current state");
  assert.ok(!stoppedMessages.some((message) =>
    message.type === "boot.stage" || message.type === "system.status"
    || message.type === "process.snapshot" || message.type === "syscall.trace"));
  stoppedSocket.close();
  console.log("Stopped QEMU does not replay stale runtime state: PASS");
  assert.match(output, /MiniRV-OS shell\r\n\$ /);
  console.log("WebSocket -> Host Bridge -> QEMU stdin -> UART/Console -> /sh: PASS");
  console.log("/sh -> UART -> QEMU stdout -> Host Bridge -> WebSocket: PASS");
} finally {
  socket?.close();
  await bridge.close();
  await rm(isolatedRoot, { recursive: true, force: true });
}
