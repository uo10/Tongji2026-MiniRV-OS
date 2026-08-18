import assert from "node:assert/strict";
import test from "node:test";

import { parseClientMessage } from "../src/protocol/messages.js";
import { QemuManager } from "../src/qemu/QemuManager.js";

test("accepts lifecycle actions and opaque terminal input", () => {
  assert.deepEqual(parseClientMessage('{"type":"qemu.start"}'), { type: "qemu.start" });
  assert.deepEqual(parseClientMessage('{"type":"terminal.input","data":"echo hello\\r"}'), {
    type: "terminal.input",
    data: "echo hello\r",
  });
  assert.deepEqual(parseClientMessage('{"type":"fs.refresh"}'), { type: "fs.refresh" });
  assert.deepEqual(parseClientMessage('{"type":"state.refresh"}'), { type: "state.refresh" });
  assert.deepEqual(parseClientMessage('{"type":"fs.read","inode":7}'), {
    type: "fs.read",
    inode: 7,
  });
});

test("rejects unknown commands and oversized terminal input", () => {
  assert.throws(() => parseClientMessage('{"type":"shell.command","data":"ls"}'));
  assert.throws(() =>
    parseClientMessage(JSON.stringify({ type: "terminal.input", data: "x".repeat(4097) })),
  );
  assert.throws(() => parseClientMessage('{"type":"fs.read","inode":0}'));
});

test("QEMU launch arguments match the production make qemu path", () => {
  const manager = new QemuManager({
    projectRoot: "/repo",
    executable: "qemu-system-riscv64",
    cpus: 1,
    memory: "128M",
  });
  assert.deepEqual(manager.getLaunchSpec(), {
    executable: "qemu-system-riscv64",
    cwd: "/repo",
    args: [
      "-machine", "virt",
      "-global", "virtio-mmio.force-legacy=true",
      "-bios", "none",
      "-kernel", "/repo/boot/build/minirv-boot.elf",
      "-m", "128M",
      "-smp", "1",
      "-drive", "file=/repo/fs.img,format=raw,if=none,id=minirvfs",
      "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
      "-nographic",
      "-no-reboot",
    ],
  });
  assert.equal(manager.getProjectRoot(), "/repo");
  assert.equal(manager.getFilesystemPath(), "/repo/fs.img");
});
