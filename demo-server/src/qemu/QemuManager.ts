import { access } from "node:fs/promises";
import { constants } from "node:fs";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { EventEmitter } from "node:events";
import { spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import { StringDecoder } from "node:string_decoder";

import type { QemuStatus } from "../protocol/messages.js";

export interface QemuManagerOptions {
  projectRoot?: string;
  executable?: string;
  kernelPath?: string;
  filesystemPath?: string;
  cpus?: number;
  memory?: string;
  stopTimeoutMs?: number;
}

export interface QemuLaunchSpec {
  executable: string;
  args: string[];
  cwd: string;
}

export interface QemuStatusSnapshot {
  status: QemuStatus;
  pid?: number;
  exitCode?: number | null;
  signal?: NodeJS.Signals | null;
}

export interface QemuOutput {
  stream: "stdout" | "stderr";
  data: string;
}

function defaultProjectRoot(): string {
  return resolve(dirname(fileURLToPath(import.meta.url)), "../../..");
}

export class QemuManager extends EventEmitter {
  private readonly projectRoot: string;
  private readonly executable: string;
  private readonly kernelPath: string;
  private readonly filesystemPath: string;
  private readonly cpus: number;
  private readonly memory: string;
  private readonly stopTimeoutMs: number;
  private child: ChildProcessWithoutNullStreams | null = null;
  private snapshot: QemuStatusSnapshot = { status: "stopped" };
  private stopRequested = false;

  constructor(options: QemuManagerOptions = {}) {
    super();
    this.projectRoot = resolve(options.projectRoot ?? defaultProjectRoot());
    this.executable = options.executable ?? process.env.QEMU ?? "qemu-system-riscv64";
    this.kernelPath = resolve(
      this.projectRoot,
      options.kernelPath ?? process.env.KERNEL_ELF ?? "boot/build/minirv-boot.elf",
    );
    this.filesystemPath = resolve(
      this.projectRoot,
      options.filesystemPath ?? process.env.FS_IMAGE ?? "fs.img",
    );
    this.cpus = options.cpus ?? Number.parseInt(process.env.CPUS ?? "1", 10);
    this.memory = options.memory ?? process.env.MEMORY ?? "128M";
    this.stopTimeoutMs = options.stopTimeoutMs ?? 3000;

    if (!Number.isInteger(this.cpus) || this.cpus < 1) {
      throw new Error("CPUS must be a positive integer");
    }
  }

  getStatus(): QemuStatusSnapshot {
    return { ...this.snapshot };
  }

  getProjectRoot(): string {
    return this.projectRoot;
  }

  getFilesystemPath(): string {
    return this.filesystemPath;
  }

  getLaunchSpec(): QemuLaunchSpec {
    return {
      executable: this.executable,
      cwd: this.projectRoot,
      args: [
        "-machine",
        "virt",
        "-global",
        "virtio-mmio.force-legacy=true",
        "-bios",
        "none",
        "-kernel",
        this.kernelPath,
        "-m",
        this.memory,
        "-smp",
        String(this.cpus),
        "-drive",
        `file=${this.filesystemPath},format=raw,if=none,id=minirvfs`,
        "-device",
        "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-nographic",
        "-no-reboot",
      ],
    };
  }

  async start(): Promise<void> {
    if (this.child !== null) {
      throw new Error("QEMU is already running");
    }

    await Promise.all([
      access(this.kernelPath, constants.R_OK),
      access(this.filesystemPath, constants.R_OK | constants.W_OK),
    ]);

    this.stopRequested = false;
    this.updateStatus({ status: "starting" });
    const spec = this.getLaunchSpec();
    const child = spawn(spec.executable, spec.args, {
      cwd: spec.cwd,
      env: process.env,
      shell: false,
      stdio: ["pipe", "pipe", "pipe"],
    });
    this.child = child;

    const stdoutDecoder = new StringDecoder("utf8");
    const stderrDecoder = new StringDecoder("utf8");
    child.stdout.on("data", (chunk: Buffer) => {
      this.emitOutput("stdout", stdoutDecoder.write(chunk));
    });
    child.stderr.on("data", (chunk: Buffer) => {
      this.emitOutput("stderr", stderrDecoder.write(chunk));
    });
    child.once("spawn", () => {
      if (this.child === child) {
        this.updateStatus({ status: "running", pid: child.pid });
      }
    });
    child.once("error", (error) => {
      this.emit("managerError", error);
    });
    child.once("close", (exitCode, signal) => {
      const stdoutTail = stdoutDecoder.end();
      const stderrTail = stderrDecoder.end();
      if (stdoutTail) this.emitOutput("stdout", stdoutTail);
      if (stderrTail) this.emitOutput("stderr", stderrTail);
      if (this.child === child) this.child = null;
      this.updateStatus({
        status: this.stopRequested ? "stopped" : "exited",
        exitCode,
        signal,
      });
      this.stopRequested = false;
    });
  }

  write(data: string): void {
    if (this.child === null || this.snapshot.status !== "running") {
      throw new Error("QEMU is not running");
    }
    if (!this.child.stdin.write(data)) {
      this.child.stdin.once("drain", () => this.emit("inputDrain"));
    }
  }

  async stop(): Promise<void> {
    const child = this.child;
    if (child === null) {
      this.updateStatus({ status: "stopped" });
      return;
    }

    this.stopRequested = true;
    this.updateStatus({ status: "stopping", pid: child.pid });

    await new Promise<void>((resolveStop) => {
      let finished = false;
      const finish = (): void => {
        if (finished) return;
        finished = true;
        clearTimeout(forceTimer);
        resolveStop();
      };
      const forceTimer = setTimeout(() => {
        if (this.child === child) child.kill("SIGKILL");
      }, this.stopTimeoutMs);
      forceTimer.unref();
      child.once("close", finish);
      if (!child.kill("SIGTERM")) finish();
    });
  }

  async restart(): Promise<void> {
    await this.stop();
    await this.start();
  }

  private emitOutput(stream: QemuOutput["stream"], data: string): void {
    if (data.length > 0) this.emit("output", { stream, data } satisfies QemuOutput);
  }

  private updateStatus(snapshot: QemuStatusSnapshot): void {
    this.snapshot = snapshot;
    this.emit("status", this.getStatus());
  }
}
