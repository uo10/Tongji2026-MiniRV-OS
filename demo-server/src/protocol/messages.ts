import type {
  BootStage,
  ProcessObservation,
  SyscallPhase,
} from "../observability/UartEventParser.js";
import type { FsEntryDetail, FsImageSnapshot } from "../fs/FsImageReader.js";

export type QemuStatus =
  | "stopped"
  | "starting"
  | "running"
  | "stopping"
  | "exited";

export type ClientMessage =
  | { type: "qemu.start" }
  | { type: "qemu.stop" }
  | { type: "qemu.restart" }
  | { type: "state.refresh" }
  | { type: "fs.refresh" }
  | { type: "fs.read"; inode: number }
  | { type: "terminal.input"; data: string };

export type ServerMessage =
  | {
      type: "qemu.status";
      status: QemuStatus;
      pid?: number;
      exitCode?: number | null;
      signal?: NodeJS.Signals | null;
    }
  | {
      type: "terminal.output";
      stream: "stdout" | "stderr";
      data: string;
    }
  | { type: "boot.stage"; stage: BootStage }
  | {
      type: "system.status";
      cpus: number;
      ticks: number;
      processes: number;
      totalPages: number;
      freePages: number;
      usedPages: number;
    }
  | { type: "process.snapshot"; tick: number; processes: ProcessObservation[] }
  | {
      type: "syscall.trace";
      phase: SyscallPhase;
      pid: number;
      id: number;
      name: string;
      ret?: number;
      tick: number;
    }
  | { type: "fs.snapshot"; snapshot: FsImageSnapshot }
  | { type: "fs.entry"; entry: FsEntryDetail }
  | { type: "fs.error"; code: "busy" | "invalid_image"; message: string }
  | { type: "error"; code: string; message: string };

const actionTypes = new Set([
  "qemu.start",
  "qemu.stop",
  "qemu.restart",
  "state.refresh",
  "fs.refresh",
]);

export function parseClientMessage(raw: string): ClientMessage {
  let value: unknown;

  try {
    value = JSON.parse(raw);
  } catch {
    throw new Error("message is not valid JSON");
  }

  if (typeof value !== "object" || value === null || !("type" in value)) {
    throw new Error("message must be an object with a type");
  }

  const candidate = value as Record<string, unknown>;
  if (typeof candidate.type !== "string") {
    throw new Error("message type must be a string");
  }

  if (actionTypes.has(candidate.type)) {
    return { type: candidate.type } as ClientMessage;
  }

  if (candidate.type === "terminal.input") {
    if (typeof candidate.data !== "string") {
      throw new Error("terminal.input data must be a string");
    }
    if (candidate.data.length > 4096) {
      throw new Error("terminal.input data exceeds 4096 characters");
    }
    return { type: "terminal.input", data: candidate.data };
  }

  if (candidate.type === "fs.read") {
    if (!Number.isSafeInteger(candidate.inode) || (candidate.inode as number) <= 0) {
      throw new Error("fs.read inode must be a positive integer");
    }
    return { type: "fs.read", inode: candidate.inode as number };
  }

  throw new Error(`unsupported message type: ${candidate.type}`);
}
