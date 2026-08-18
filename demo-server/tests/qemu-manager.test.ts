import assert from "node:assert/strict";
import { chmod, mkdtemp, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";

import {
  QemuManager,
  type QemuOutput,
  type QemuStatusSnapshot,
} from "../src/qemu/QemuManager.js";

async function waitFor(
  predicate: () => boolean,
  subscribe: (listener: () => void) => void,
  description: string,
): Promise<void> {
  if (predicate()) return;
  await new Promise<void>((resolveWait, reject) => {
    const timeout = setTimeout(() => reject(new Error(`timed out waiting for ${description}`)), 3000);
    subscribe(() => {
      if (!predicate()) return;
      clearTimeout(timeout);
      resolveWait();
    });
  });
}

test("manages start, terminal streams, stop, restart, and unexpected exit", async () => {
  const root = await mkdtemp(join(tmpdir(), "minirv-qemu-manager-"));
  const executable = join(root, "fake-qemu");
  await writeFile(join(root, "kernel.elf"), "kernel");
  await writeFile(join(root, "fs.img"), "filesystem");
  await writeFile(
    executable,
    "#!/bin/sh\ntrap 'exit 0' TERM\nprintf 'fake-uart-ready\\n'\nwhile IFS= read -r line; do\n  printf 'uart:%s\\n' \"$line\"\n  if [ \"$line\" = crash ]; then exit 7; fi\ndone\n",
  );
  await chmod(executable, 0o700);

  const manager = new QemuManager({
    projectRoot: root,
    executable,
    kernelPath: "kernel.elf",
    filesystemPath: "fs.img",
    stopTimeoutMs: 500,
  });
  const statuses: QemuStatusSnapshot[] = [];
  let output = "";
  manager.on("status", (status: QemuStatusSnapshot) => statuses.push(status));
  manager.on("output", (message: QemuOutput) => {
    output += message.data;
  });

  try {
    await manager.start();
    await waitFor(
      () => manager.getStatus().status === "running",
      (listener) => manager.on("status", listener),
      "running state",
    );
    manager.write("hello\n");
    await waitFor(
      () => output.includes("uart:hello"),
      (listener) => manager.on("output", listener),
      "stdout forwarding",
    );

    await manager.stop();
    assert.equal(manager.getStatus().status, "stopped");

    await manager.restart();
    await waitFor(
      () => manager.getStatus().status === "running",
      (listener) => manager.on("status", listener),
      "running state after restart",
    );
    manager.write("crash\n");
    await waitFor(
      () => manager.getStatus().status === "exited",
      (listener) => manager.on("status", listener),
      "unexpected exit state",
    );
    assert.equal(manager.getStatus().exitCode, 7);
    assert.ok(statuses.some((status) => status.status === "stopping"));
  } finally {
    await manager.stop();
    await rm(root, { recursive: true, force: true });
  }
});
