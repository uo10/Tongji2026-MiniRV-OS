import assert from "node:assert/strict";
import { chmod, mkdtemp, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import test from "node:test";

import WebSocket from "ws";

import { BridgeServer } from "../src/BridgeServer.js";
import { QemuManager } from "../src/qemu/QemuManager.js";
import type { ServerMessage } from "../src/protocol/messages.js";

async function waitUntil(
  predicate: () => boolean,
  subscribe: (listener: () => void) => void,
  description: string,
): Promise<void> {
  if (predicate()) return;
  await new Promise<void>((resolveWait, reject) => {
    const timeout = setTimeout(
      () => reject(new Error(`timed out waiting for ${description}`)),
      3000,
    );
    subscribe(() => {
      if (!predicate()) return;
      clearTimeout(timeout);
      resolveWait();
    });
  });
}

test("broadcasts an unexpected QEMU exit and its real output over WebSocket", async () => {
  const temporaryRoot = await mkdtemp(join(tmpdir(), "minirv-bridge-exit-"));
  const executable = join(temporaryRoot, "fake-qemu");
  const kernelPath = join(temporaryRoot, "kernel.elf");
  const imagePath = join(temporaryRoot, "fs.img");
  await writeFile(kernelPath, "kernel");
  await writeFile(imagePath, "filesystem");
  await writeFile(
    executable,
    "#!/bin/sh\nprintf 'fake-uart-ready\\n'\nIFS= read -r line\n"
      + "printf 'uart:%s\\n' \"$line\"\nexit 7\n",
  );
  await chmod(executable, 0o700);

  const bridge = new BridgeServer({
    host: "127.0.0.1",
    port: 0,
    qemu: new QemuManager({
      projectRoot: resolve(import.meta.dirname, "../.."),
      executable,
      kernelPath,
      filesystemPath: imagePath,
      stopTimeoutMs: 500,
    }),
  });
  let socket: WebSocket | undefined;
  const messages: ServerMessage[] = [];
  const listeners = new Set<() => void>();

  try {
    const port = await bridge.listen();
    socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
    socket.on("message", (raw) => {
      messages.push(JSON.parse(raw.toString()) as ServerMessage);
      for (const listener of listeners) listener();
    });
    await new Promise<void>((resolveOpen, reject) => {
      socket?.once("open", resolveOpen);
      socket?.once("error", reject);
    });

    socket.send(JSON.stringify({ type: "qemu.start" }));
    await waitUntil(
      () => messages.some(
        (message) => message.type === "qemu.status" && message.status === "running",
      ),
      (listener) => listeners.add(listener),
      "running status",
    );
    socket.send(JSON.stringify({ type: "terminal.input", data: "crash\n" }));
    await waitUntil(
      () => messages.some(
        (message) => message.type === "qemu.status"
          && message.status === "exited"
          && message.exitCode === 7,
      ),
      (listener) => listeners.add(listener),
      "unexpected exit status",
    );
    const terminalOutput = messages
      .filter((message) => message.type === "terminal.output")
      .map((message) => message.data)
      .join("");
    assert.match(terminalOutput, /fake-uart-ready/);
    assert.match(terminalOutput, /uart:crash/);
  } finally {
    socket?.close();
    await bridge.close();
    await rm(temporaryRoot, { recursive: true, force: true });
  }
});
