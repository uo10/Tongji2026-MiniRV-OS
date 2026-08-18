import { open, readFile } from "node:fs/promises";
import { basename, resolve } from "node:path";

export type FsEntryType = "directory" | "file" | "device";

export interface FsSuperblock {
  magic: number;
  formatVersion: number;
  totalBlocks: number;
  blockSize: number;
  inodeCount: number;
  inodeStart: number;
  inodeBlocks: number;
  bitmapStart: number;
  bitmapBlocks: number;
  journalStart: number;
  journalBlocks: number;
  dataStart: number;
  dataBlocks: number;
}

export interface FsTreeEntry {
  name: string;
  path: string;
  inode: number;
  type: FsEntryType;
  size: number;
  dataBlocks: number[];
  children?: FsTreeEntry[];
}

export interface FsImageSnapshot {
  source: string;
  imageSize: number;
  superblock: FsSuperblock;
  root: FsTreeEntry;
}

export interface FsEntryDetail extends FsTreeEntry {
  content?: string;
  contentEncoding?: "utf8" | "base64";
}

export interface FsImageReaderOptions {
  imagePath: string;
  formatHeaderPath: string;
  stableReadAttempts?: number;
}

interface FsFormat {
  magic: number;
  version: number;
  blockSize: number;
  littleEndian: number;
  rootInode: number;
  nameMax: number;
  directBlocks: number;
  journalMaxEntries: number;
  superblockSize: number;
  inodeSize: number;
  directoryEntrySize: number;
  directoryType: number;
  fileType: number;
  deviceType: number;
}

interface DiskInode {
  type: FsEntryType;
  size: number;
  blocks: number[];
}

const superblockDiskBlock = 1;

function numericDefine(header: string, name: string): number {
  const match = header.match(new RegExp(
    `^\\s*#define\\s+${name}\\s+(0[xX][0-9a-fA-F]+|[0-9]+)U?\\b`,
    "m",
  ));
  if (match === null) throw new Error(`fs_format.h is missing numeric ${name}`);
  const value = Number.parseInt(match[1], 0);
  if (!Number.isSafeInteger(value)) throw new Error(`invalid ${name} in fs_format.h`);
  return value;
}

function numericEnum(header: string, name: string): number {
  const match = header.match(new RegExp(`\\b${name}\\s*=\\s*([0-9]+)\\b`));
  if (match === null) throw new Error(`fs_format.h is missing enum ${name}`);
  return Number.parseInt(match[1], 10);
}

async function loadFormat(headerPath: string): Promise<FsFormat> {
  const header = await readFile(headerPath, "utf8");
  const format = {
    magic: numericDefine(header, "MINIRV_FS_MAGIC"),
    version: numericDefine(header, "MINIRV_FS_FORMAT_VERSION"),
    blockSize: numericDefine(header, "MINIRV_FS_BLOCK_SIZE"),
    littleEndian: numericDefine(header, "MINIRV_FS_DISK_LITTLE_ENDIAN"),
    rootInode: numericDefine(header, "MINIRV_FS_ROOT_INODE"),
    nameMax: numericDefine(header, "MINIRV_FS_NAME_MAX"),
    directBlocks: numericDefine(header, "MINIRV_FS_DIRECT_BLOCKS"),
    journalMaxEntries: numericDefine(header, "MINIRV_FS_JOURNAL_MAX_ENTRIES"),
    superblockSize: numericDefine(header, "MINIRV_FS_SUPERBLOCK_DISK_SIZE"),
    inodeSize: numericDefine(header, "MINIRV_FS_DISK_INODE_SIZE"),
    directoryEntrySize: numericDefine(header, "MINIRV_FS_DIR_ENTRY_SIZE"),
    directoryType: numericEnum(header, "MINIRV_INODE_DIRECTORY"),
    fileType: numericEnum(header, "MINIRV_INODE_FILE"),
    deviceType: numericEnum(header, "MINIRV_INODE_DEVICE"),
  };
  if (format.littleEndian !== 1) throw new Error("only the current little-endian fs format is supported");
  return format;
}

function allZero(buffer: Buffer): boolean {
  for (const byte of buffer) if (byte !== 0) return false;
  return true;
}

function typeName(value: number, format: FsFormat): FsEntryType {
  if (value === format.directoryType) return "directory";
  if (value === format.fileType) return "file";
  if (value === format.deviceType) return "device";
  throw new Error(`inode has unsupported type ${value}`);
}

function decodeName(bytes: Buffer): string {
  const zero = bytes.indexOf(0);
  const nameBytes = zero < 0 ? bytes : bytes.subarray(0, zero);
  if (nameBytes.length === 0 || nameBytes.includes(0x2f)) throw new Error("invalid directory entry name");
  if (zero >= 0 && bytes.subarray(zero).some((byte) => byte !== 0)) {
    throw new Error("invalid bytes after directory name terminator");
  }
  return new TextDecoder("utf-8", { fatal: true }).decode(nameBytes);
}

function textContent(data: Buffer): string | null {
  let decoded: string;
  try {
    decoded = new TextDecoder("utf-8", { fatal: true }).decode(data);
  } catch {
    return null;
  }
  for (const character of decoded) {
    const code = character.codePointAt(0) ?? 0;
    if (code === 0 || (code < 0x20 && character !== "\n" && character !== "\r" && character !== "\t")) {
      return null;
    }
  }
  return decoded;
}

export class FsImageBusyError extends Error {
  constructor() {
    super("fs.img changed during the read or has a committed journal transaction; retry refresh");
    this.name = "FsImageBusyError";
  }
}

export class FsImageReader {
  readonly imagePath: string;
  readonly formatHeaderPath: string;
  private readonly stableReadAttempts: number;

  constructor(options: FsImageReaderOptions) {
    this.imagePath = resolve(options.imagePath);
    this.formatHeaderPath = resolve(options.formatHeaderPath);
    this.stableReadAttempts = options.stableReadAttempts ?? 4;
    if (!Number.isInteger(this.stableReadAttempts) || this.stableReadAttempts < 1) {
      throw new Error("stableReadAttempts must be a positive integer");
    }
  }

  async readSnapshot(): Promise<FsImageSnapshot> {
    const format = await loadFormat(this.formatHeaderPath);
    const image = await this.readStableImage(format);
    const superblock = this.readSuperblock(image, format);
    const visitedDirectories = new Set<number>();
    const root = this.readTree(image, format, superblock, format.rootInode, "/", "/", visitedDirectories);
    return { source: basename(this.imagePath), imageSize: image.length, superblock, root };
  }

  async readEntry(inodeNumber: number): Promise<FsEntryDetail> {
    if (!Number.isInteger(inodeNumber) || inodeNumber <= 0) throw new Error("inode must be positive");
    const format = await loadFormat(this.formatHeaderPath);
    const image = await this.readStableImage(format);
    const superblock = this.readSuperblock(image, format);
    const inode = this.readInode(image, format, superblock, inodeNumber);
    const dataBlocks = this.dataBlockNumbers(image, format, superblock, inode);
    const detail: FsEntryDetail = {
      name: inodeNumber === format.rootInode ? "/" : `inode ${inodeNumber}`,
      path: inodeNumber === format.rootInode ? "/" : "",
      inode: inodeNumber,
      type: inode.type,
      size: inode.size,
      dataBlocks,
    };
    if (inode.type === "directory") {
      detail.children = this.readDirectoryEntries(image, format, superblock, inode, "/").map((entry) => {
        const child = this.readInode(image, format, superblock, entry.inode);
        return {
          name: entry.name,
          path: "",
          inode: entry.inode,
          type: child.type,
          size: child.size,
          dataBlocks: this.dataBlockNumbers(image, format, superblock, child),
        };
      });
    } else if (inode.type === "file") {
      const data = this.readInodeData(image, format, superblock, inode);
      const text = textContent(data);
      detail.content = text ?? data.toString("base64");
      detail.contentEncoding = text === null ? "base64" : "utf8";
    }
    return detail;
  }

  private async readStableImage(format: FsFormat): Promise<Buffer> {
    for (let attempt = 0; attempt < this.stableReadAttempts; attempt += 1) {
      const handle = await open(this.imagePath, "r");
      try {
        const before = await handle.stat({ bigint: true });
        const superblockBuffer = Buffer.alloc(format.superblockSize);
        const superblockRead = await handle.read(
          superblockBuffer, 0, superblockBuffer.length, format.blockSize,
        );
        if (superblockRead.bytesRead !== format.superblockSize) throw new Error("truncated superblock");
        const journalStart = superblockBuffer.readUInt32LE(36);
        const journalOffset = journalStart * format.blockSize;
        const journalBefore = Buffer.alloc(format.blockSize);
        const journalBeforeRead = await handle.read(
          journalBefore, 0, journalBefore.length, journalOffset,
        );
        if (journalBeforeRead.bytesRead !== format.blockSize) throw new Error("truncated journal header");
        const image = await handle.readFile();
        const journalAfter = Buffer.alloc(format.blockSize);
        const journalAfterRead = await handle.read(
          journalAfter, 0, journalAfter.length, journalOffset,
        );
        if (journalAfterRead.bytesRead !== format.blockSize) throw new Error("truncated journal header");
        const after = await handle.stat({ bigint: true });
        if (
          before.size === after.size &&
          before.mtimeNs === after.mtimeNs &&
          allZero(journalBefore) &&
          allZero(journalAfter)
        ) return image;
      } finally {
        await handle.close();
      }
      await new Promise<void>((resolveRetry) => setTimeout(resolveRetry, 15));
    }
    throw new FsImageBusyError();
  }

  private readSuperblock(image: Buffer, format: FsFormat): FsSuperblock {
    const offset = superblockDiskBlock * format.blockSize;
    if (offset + format.superblockSize > image.length) throw new Error("truncated fs.img superblock");
    const values = Array.from({ length: 13 }, (_, index) => image.readUInt32LE(offset + index * 4));
    const superblock: FsSuperblock = {
      magic: values[0], formatVersion: values[1], totalBlocks: values[2], blockSize: values[3],
      inodeCount: values[4], inodeStart: values[5], inodeBlocks: values[6],
      bitmapStart: values[7], bitmapBlocks: values[8], journalStart: values[9],
      journalBlocks: values[10], dataStart: values[11], dataBlocks: values[12],
    };
    if (
      superblock.magic !== format.magic || superblock.formatVersion !== format.version ||
      superblock.blockSize !== format.blockSize || superblock.inodeCount <= format.rootInode ||
      superblock.inodeStart !== 2 ||
      superblock.inodeBlocks * Math.floor(format.blockSize / format.inodeSize) < superblock.inodeCount ||
      superblock.bitmapStart !== superblock.inodeStart + superblock.inodeBlocks ||
      superblock.journalStart !== superblock.bitmapStart + superblock.bitmapBlocks ||
      superblock.journalBlocks !== 1 + format.journalMaxEntries ||
      superblock.dataStart !== superblock.journalStart + superblock.journalBlocks ||
      superblock.dataBlocks !== superblock.totalBlocks - superblock.dataStart ||
      superblock.totalBlocks * superblock.blockSize > image.length
    ) throw new Error("fs.img superblock does not match current fs_format.h");
    return superblock;
  }

  private readInode(image: Buffer, format: FsFormat, superblock: FsSuperblock, inodeNumber: number): DiskInode {
    if (inodeNumber <= 0 || inodeNumber >= superblock.inodeCount) throw new Error(`invalid inode ${inodeNumber}`);
    const offset = superblock.inodeStart * format.blockSize + inodeNumber * format.inodeSize;
    if (offset + format.inodeSize > image.length) throw new Error(`truncated inode ${inodeNumber}`);
    const blocks = Array.from(
      { length: format.directBlocks + 1 },
      (_, index) => image.readUInt32LE(offset + 12 + index * 4),
    );
    return {
      type: typeName(image.readUInt16LE(offset), format),
      size: image.readUInt32LE(offset + 8),
      blocks,
    };
  }

  private checkedBlock(image: Buffer, superblock: FsSuperblock, block: number): Buffer {
    if (block < superblock.dataStart || block >= superblock.totalBlocks) {
      throw new Error(`inode references invalid data block ${block}`);
    }
    const offset = block * superblock.blockSize;
    if (offset + superblock.blockSize > image.length) throw new Error(`truncated data block ${block}`);
    return image.subarray(offset, offset + superblock.blockSize);
  }

  private dataBlockNumbers(
    image: Buffer,
    format: FsFormat,
    superblock: FsSuperblock,
    inode: DiskInode,
  ): number[] {
    const required = Math.ceil(inode.size / format.blockSize);
    const maximum = format.directBlocks + format.blockSize / 4;
    if (required > maximum) throw new Error("inode size exceeds current single-indirect format");
    const result: number[] = [];
    for (let logical = 0; logical < required; logical += 1) {
      let block: number;
      if (logical < format.directBlocks) {
        block = inode.blocks[logical];
      } else {
        const indirect = this.checkedBlock(image, superblock, inode.blocks[format.directBlocks]);
        block = indirect.readUInt32LE((logical - format.directBlocks) * 4);
      }
      this.checkedBlock(image, superblock, block);
      result.push(block);
    }
    return result;
  }

  private readInodeData(image: Buffer, format: FsFormat, superblock: FsSuperblock, inode: DiskInode): Buffer {
    const blocks = this.dataBlockNumbers(image, format, superblock, inode);
    const data = Buffer.alloc(inode.size);
    let copied = 0;
    for (const block of blocks) {
      const chunk = Math.min(format.blockSize, inode.size - copied);
      this.checkedBlock(image, superblock, block).copy(data, copied, 0, chunk);
      copied += chunk;
    }
    return data;
  }

  private readDirectoryEntries(
    image: Buffer,
    format: FsFormat,
    superblock: FsSuperblock,
    inode: DiskInode,
    path: string,
  ): Array<{ name: string; inode: number }> {
    if (inode.size % format.directoryEntrySize !== 0) throw new Error(`directory ${path} has invalid size`);
    const data = this.readInodeData(image, format, superblock, inode);
    const entries: Array<{ name: string; inode: number }> = [];
    for (let offset = 0; offset < data.length; offset += format.directoryEntrySize) {
      const inodeNumber = data.readUInt32LE(offset);
      if (inodeNumber === 0) continue;
      if (inodeNumber >= superblock.inodeCount) throw new Error(`directory ${path} references invalid inode`);
      const name = decodeName(data.subarray(offset + 4, offset + 4 + format.nameMax));
      if (name !== "." && name !== "..") entries.push({ name, inode: inodeNumber });
    }
    return entries;
  }

  private readTree(
    image: Buffer,
    format: FsFormat,
    superblock: FsSuperblock,
    inodeNumber: number,
    name: string,
    path: string,
    visitedDirectories: Set<number>,
  ): FsTreeEntry {
    const inode = this.readInode(image, format, superblock, inodeNumber);
    const node: FsTreeEntry = {
      name, path, inode: inodeNumber, type: inode.type, size: inode.size,
      dataBlocks: this.dataBlockNumbers(image, format, superblock, inode),
    };
    if (inode.type === "directory") {
      if (visitedDirectories.has(inodeNumber)) throw new Error(`directory cycle at ${path}`);
      visitedDirectories.add(inodeNumber);
      node.children = this.readDirectoryEntries(image, format, superblock, inode, path)
        .map((entry) => this.readTree(
          image, format, superblock, entry.inode, entry.name,
          path === "/" ? `/${entry.name}` : `${path}/${entry.name}`,
          visitedDirectories,
        ));
      visitedDirectories.delete(inodeNumber);
    }
    return node;
  }
}
