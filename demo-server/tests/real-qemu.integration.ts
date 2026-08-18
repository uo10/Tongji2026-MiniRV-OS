import assert from "node:assert/strict";
import { resolve } from "node:path";

import WebSocket from "ws";

import { BridgeServer } from "../src/BridgeServer.js";
import { QemuManager } from "../src/qemu/QemuManager.js";
import type { ServerMessage } from "../src/protocol/messages.js";

const projectRoot = resolve(import.meta.dirname, "../..");
const bridge = new BridgeServer({
  host: "127.0.0.1",
  port: 0,
  qemu: new QemuManager({ projectRoot, cpus: 1, memory: "128M" }),
});

let socket: WebSocket | undefined;
let output = "";
const messages: ServerMessage[] = [];
const waiters = new Set<() => void>();

function notify(): void {
  for (const waiter of waiters) waiter();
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

try {
  const port = await bridge.listen();
  socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
  socket.on("message", (raw) => {
    const message = JSON.parse(raw.toString()) as ServerMessage;
    messages.push(message);
    if (message.type === "terminal.output") output += message.data;
    notify();
  });
  await new Promise<void>((resolveOpen, reject) => {
    socket?.once("open", resolveOpen);
    socket?.once("error", reject);
  });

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

  socket.send(JSON.stringify({ type: "qemu.stop" }));
  await waitUntil(
    () => messages.some((message) => message.type === "qemu.status" && message.status === "stopped"),
    "QEMU stopped state",
  );
  assert.match(output, /MiniRV-OS shell\r\n\$ /);
  console.log("WebSocket -> Host Bridge -> QEMU stdin -> UART/Console -> /sh: PASS");
  console.log("/sh -> UART -> QEMU stdout -> Host Bridge -> WebSocket: PASS");
} finally {
  socket?.close();
  await bridge.close();
}
