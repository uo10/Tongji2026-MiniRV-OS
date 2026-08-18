import { createServer, type Server } from "node:http";
import { resolve } from "node:path";

import WebSocket, { WebSocketServer } from "ws";

import {
  UartEventParser,
  type BootStage,
  type KernelEvent,
  type ParsedUartItem,
} from "./observability/UartEventParser.js";
import { QemuManager, type QemuOutput, type QemuStatusSnapshot } from "./qemu/QemuManager.js";
import { parseClientMessage, type ServerMessage } from "./protocol/messages.js";
import { FsImageBusyError, FsImageReader } from "./fs/FsImageReader.js";

const syscallNames: Readonly<Record<number, string>> = {
  1: "fork", 2: "exit", 3: "wait", 4: "exec", 5: "read", 6: "write",
  7: "open", 8: "close", 9: "create", 10: "unlink", 11: "mkdir",
  12: "chdir", 13: "dup", 14: "pipe", 15: "fstat", 18: "kill", 19: "readdir",
};

const syscallHistoryLimit = 256;

export interface BridgeServerOptions {
  host?: string;
  port?: number;
  qemu?: QemuManager;
  fsReader?: FsImageReader;
}

export class BridgeServer {
  readonly qemu: QemuManager;
  readonly fsReader: FsImageReader;
  private readonly host: string;
  private readonly port: number;
  private readonly httpServer: Server;
  private readonly webSocketServer: WebSocketServer;
  private readonly uartEventParser = new UartEventParser();
  private readonly completedBootStages: BootStage[] = [];
  private latestSystemStatus: ServerMessage | null = null;
  private latestProcessSnapshot: ServerMessage | null = null;
  private readonly syscallHistory: ServerMessage[] = [];
  private lifecycleQueue: Promise<void> = Promise.resolve();

  constructor(options: BridgeServerOptions = {}) {
    this.host = options.host ?? "127.0.0.1";
    this.port = options.port ?? 8080;
    this.qemu = options.qemu ?? new QemuManager();
    this.fsReader = options.fsReader ?? new FsImageReader({
      imagePath: this.qemu.getFilesystemPath(),
      formatHeaderPath: resolve(
        this.qemu.getProjectRoot(),
        "kernel/io/filesystem/fs_format.h",
      ),
    });
    if (this.fsReader.imagePath !== this.qemu.getFilesystemPath()) {
      throw new Error("FsImageReader must read the same fs.img used by QEMU");
    }

    this.httpServer = createServer((request, response) => {
      if (request.url === "/health") {
        response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
        response.end(JSON.stringify({ ok: true, qemu: this.qemu.getStatus() }));
        return;
      }
      response.writeHead(404, { "content-type": "text/plain; charset=utf-8" });
      response.end("Not found\n");
    });

    this.webSocketServer = new WebSocketServer({
      noServer: true,
      maxPayload: 64 * 1024,
      perMessageDeflate: false,
    });
    this.httpServer.on("upgrade", (request, socket, head) => {
      if (request.url !== "/ws") {
        socket.write("HTTP/1.1 404 Not Found\r\nConnection: close\r\n\r\n");
        socket.destroy();
        return;
      }
      this.webSocketServer.handleUpgrade(request, socket, head, (client) => {
        this.webSocketServer.emit("connection", client, request);
      });
    });

    this.webSocketServer.on("connection", (client) => {
      client.on("message", (data, isBinary) => {
        if (isBinary) {
          this.sendError(client, "invalid_message", "binary messages are not supported");
          return;
        }
        void this.handleMessage(client, data.toString());
      });
    });

    this.qemu.on("output", (output: QemuOutput) => {
      if (output.stream === "stderr") {
        this.broadcast({ type: "terminal.output", ...output });
        return;
      }
      this.routeUartItems(this.uartEventParser.push(output.data));
    });
    this.qemu.on("status", (status: QemuStatusSnapshot) => {
      if (status.status === "starting") {
        this.uartEventParser.reset();
        this.resetRuntimeState();
      } else if (status.status === "stopped" || status.status === "exited") {
        this.routeUartItems(this.uartEventParser.flush());
        this.resetRuntimeState();
      }
      this.broadcast({ type: "qemu.status", ...status });
    });
    this.qemu.on("managerError", (error: Error) => {
      this.broadcast({ type: "error", code: "qemu_error", message: error.message });
    });
  }

  async listen(): Promise<number> {
    await new Promise<void>((resolveListen, reject) => {
      this.httpServer.once("error", reject);
      this.httpServer.listen(this.port, this.host, () => {
        this.httpServer.off("error", reject);
        resolveListen();
      });
    });
    const address = this.httpServer.address();
    if (address === null || typeof address === "string") {
      throw new Error("bridge server did not receive a TCP port");
    }
    return address.port;
  }

  async close(): Promise<void> {
    await this.enqueueLifecycle(() => this.qemu.stop());
    for (const client of this.webSocketServer.clients) client.close(1001, "server shutdown");
    await new Promise<void>((resolveClose) => this.webSocketServer.close(() => resolveClose()));
    await new Promise<void>((resolveClose, reject) => {
      this.httpServer.close((error) => (error ? reject(error) : resolveClose()));
    });
  }

  private async handleMessage(client: WebSocket, raw: string): Promise<void> {
    try {
      const message = parseClientMessage(raw);
      switch (message.type) {
        case "qemu.start":
          await this.enqueueLifecycle(() => this.qemu.start());
          break;
        case "qemu.stop":
          await this.enqueueLifecycle(() => this.qemu.stop());
          break;
        case "qemu.restart":
          await this.enqueueLifecycle(() => this.qemu.restart());
          break;
        case "state.refresh":
          await this.sendCurrentState(client);
          break;
        case "fs.refresh":
          await this.sendFsSnapshot(client);
          break;
        case "fs.read":
          await this.sendFsEntry(client, message.inode);
          break;
        case "terminal.input":
          this.qemu.write(message.data);
          break;
      }
    } catch (error) {
      const message = error instanceof Error ? error.message : String(error);
      this.sendError(client, "request_failed", message);
    }
  }

  private sendError(client: WebSocket, code: string, message: string): void {
    this.send(client, { type: "error", code, message });
  }

  private async sendCurrentState(client: WebSocket): Promise<void> {
    this.send(client, { type: "qemu.status", ...this.qemu.getStatus() });
    for (const stage of this.completedBootStages) {
      this.send(client, { type: "boot.stage", stage });
    }
    if (this.latestSystemStatus?.type === "system.status") {
      this.send(client, this.latestSystemStatus);
    }
    if (this.latestProcessSnapshot?.type === "process.snapshot") {
      this.send(client, this.latestProcessSnapshot);
    }
    for (const trace of this.syscallHistory) this.send(client, trace);
    await this.sendFsSnapshot(client);
  }

  private resetRuntimeState(): void {
    this.completedBootStages.length = 0;
    this.latestSystemStatus = null;
    this.latestProcessSnapshot = null;
    this.syscallHistory.length = 0;
  }

  private async sendFsSnapshot(client: WebSocket): Promise<void> {
    try {
      const message: ServerMessage = {
        type: "fs.snapshot",
        snapshot: await this.fsReader.readSnapshot(),
      };
      this.send(client, message);
    } catch (error) {
      this.sendFsError(client, error);
    }
  }

  private async sendFsEntry(client: WebSocket, inode: number): Promise<void> {
    try {
      this.send(client, { type: "fs.entry", entry: await this.fsReader.readEntry(inode) });
    } catch (error) {
      this.sendFsError(client, error);
    }
  }

  private sendFsError(client: WebSocket, error: unknown): void {
    this.send(client, {
      type: "fs.error",
      code: error instanceof FsImageBusyError ? "busy" : "invalid_image",
      message: error instanceof Error ? error.message : String(error),
    });
  }

  private routeUartItems(items: ParsedUartItem[]): void {
    for (const item of items) {
      if (item.type === "terminal") {
        this.broadcast({ type: "terminal.output", stream: "stdout", data: item.data });
      } else {
        this.routeKernelEvent(item.event);
      }
    }
  }

  private routeKernelEvent(event: KernelEvent): void {
    if (event.type === "boot") {
      if (!this.completedBootStages.includes(event.stage)) {
        this.completedBootStages.push(event.stage);
      }
      this.broadcast({ type: "boot.stage", stage: event.stage });
      return;
    }

    if (event.type === "process_snapshot") {
      const message: ServerMessage = {
        type: "process.snapshot",
        tick: event.tick,
        processes: event.processes,
      };
      this.latestProcessSnapshot = message;
      this.broadcast(message);
      return;
    }

    if (event.type === "syscall") {
      const name = syscallNames[event.id];
      if (name === undefined) return;
      const message: ServerMessage = {
        type: "syscall.trace",
        phase: event.phase,
        pid: event.pid,
        id: event.id,
        name,
        ...(event.ret === undefined ? {} : { ret: event.ret }),
        tick: event.tick,
      };
      this.syscallHistory.push(message);
      if (this.syscallHistory.length > syscallHistoryLimit) this.syscallHistory.shift();
      this.broadcast(message);
      return;
    }

    const message: ServerMessage = {
      type: "system.status",
      cpus: event.cpus,
      ticks: event.ticks,
      processes: event.processes,
      totalPages: event.total_pages,
      freePages: event.free_pages,
      usedPages: event.used_pages,
    };
    this.latestSystemStatus = message;
    this.broadcast(message);
  }

  private enqueueLifecycle(operation: () => Promise<void>): Promise<void> {
    const result = this.lifecycleQueue.then(operation, operation);
    this.lifecycleQueue = result.catch(() => undefined);
    return result;
  }

  private send(client: WebSocket, message: ServerMessage): void {
    if (client.readyState === WebSocket.OPEN) client.send(JSON.stringify(message));
  }

  private broadcast(message: ServerMessage): void {
    const encoded = JSON.stringify(message);
    for (const client of this.webSocketServer.clients) {
      if (client.readyState === WebSocket.OPEN) client.send(encoded);
    }
  }
}
