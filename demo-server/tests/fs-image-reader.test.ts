import assert from "node:assert/strict";
import { access, chmod, copyFile, mkdtemp, open, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import test from "node:test";

import { FsImageBusyError, FsImageReader } from "../src/fs/FsImageReader.js";

const projectRoot = resolve(import.meta.dirname, "../..");
const sourceImage = resolve(projectRoot, "fs.img");
const formatHeader = resolve(projectRoot, "kernel/io/filesystem/fs_format.h");
const imageAvailable = await access(sourceImage).then(() => true, () => false);

test("reads the current fs_format.h and fs.img without modifying the image", { skip: !imageAvailable }, async () => {
  const temporary = await mkdtemp(join(tmpdir(), "minirv-fs-reader-"));
  const image = join(temporary, "fs.img");
  try {
    await copyFile(sourceImage, image);
    await chmod(image, 0o444);
    const before = await readFile(image);
    const reader = new FsImageReader({ imagePath: image, formatHeaderPath: formatHeader });
    const snapshot = await reader.readSnapshot();

    assert.equal(snapshot.source, "fs.img");
    assert.equal(snapshot.superblock.magic, 0x4d525646);
    assert.equal(snapshot.superblock.formatVersion, 2);
    assert.equal(snapshot.superblock.blockSize, 1024);
    assert.equal(snapshot.root.inode, 1);
    assert.equal(snapshot.root.type, "directory");
    for (const expected of ["init", "sh", "echo", "cat", "mkdir", "rm", "ls"]) {
      assert.ok(snapshot.root.children?.some((entry) => entry.name === expected));
    }
    const shell = snapshot.root.children?.find((entry) => entry.name === "sh");
    assert.ok(shell);
    assert.ok(shell.dataBlocks.length > 12, "single-indirect data blocks must be parsed");
    const shellDetail = await reader.readEntry(shell.inode);
    assert.equal(shellDetail.contentEncoding, "base64");
    assert.equal(Buffer.from(shellDetail.content ?? "", "base64").length, shell.size);
    assert.deepEqual(await readFile(image), before, "read-only reader changed fs.img");

    await chmod(image, 0o644);
    const handle = await open(image, "r+");
    const journalOffset = snapshot.superblock.journalStart * snapshot.superblock.blockSize;
    await handle.write(Buffer.from([0x4c]), 0, 1, journalOffset);
    await handle.close();
    await chmod(image, 0o444);
    const busyReader = new FsImageReader({
      imagePath: image,
      formatHeaderPath: formatHeader,
      stableReadAttempts: 1,
    });
    await assert.rejects(() => busyReader.readSnapshot(), FsImageBusyError);
    const afterBusyRead = await readFile(image);
    assert.equal(afterBusyRead[journalOffset], 0x4c, "reader cleared or recovered the journal");
  } finally {
    await chmod(image, 0o644).catch(() => undefined);
    await rm(temporary, { recursive: true, force: true });
  }
});
