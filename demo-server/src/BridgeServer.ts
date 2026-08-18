import { createServer, type Server } from "node:http";

import WebSocket, { WebSocketServer } from "ws";

import { QemuManager, type QemuOutput, type QemuStatusSnapshot } from "./qemu/QemuManager.js";
import { parseClientMessage, type ServerMessage } from "./protocol/messages.js";

export interface BridgeServerOptions {
  host?: string;
  port?: number;
  qemu?: QemuManager;
}

export class BridgeServer {
  readonly qemu: QemuManager;
  private readonly host: string;
  private readonly port: number;
  private readonly httpServer: Server;
  private readonly webSocketServer: WebSocketServer;
  private lifecycleQueue: Promise<void> = Promise.resolve();

  constructor(options: BridgeServerOptions = {}) {
    this.host = options.host ?? "127.0.0.1";
    this.port = options.port ?? 8080;
    this.qemu = options.qemu ?? new QemuManager();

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
      this.send(client, { type: "qemu.status", ...this.qemu.getStatus() });
      client.on("message", (data, isBinary) => {
        if (isBinary) {
          this.sendError(client, "invalid_message", "binary messages are not supported");
          return;
        }
        void this.handleMessage(client, data.toString());
      });
    });

    this.qemu.on("output", (output: QemuOutput) => {
      this.broadcast({ type: "terminal.output", ...output });
    });
    this.qemu.on("status", (status: QemuStatusSnapshot) => {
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
