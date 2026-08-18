export type QemuStatus =
  | "stopped"
  | "starting"
  | "running"
  | "stopping"
  | "exited";

export type ServerMessage =
  | {
      type: "qemu.status";
      status: QemuStatus;
      pid?: number;
      exitCode?: number | null;
      signal?: string | null;
    }
  | { type: "terminal.output"; stream: "stdout" | "stderr"; data: string }
  | { type: "error"; code: string; message: string };

type MessageListener = (message: ServerMessage) => void;
type ConnectionListener = (connected: boolean) => void;

function defaultBridgeUrl(): string {
  const configured = import.meta.env.VITE_BRIDGE_URL;
  if (configured) return configured;
  return `ws://${window.location.hostname || "127.0.0.1"}:8080/ws`;
}

export class BridgeSocket {
  private socket: WebSocket | null = null;
  private reconnectTimer: number | null = null;
  private disposed = false;
  private readonly messageListeners = new Set<MessageListener>();
  private readonly connectionListeners = new Set<ConnectionListener>();

  constructor(private readonly url = defaultBridgeUrl()) {}

  connect(): void {
    if (this.disposed || this.socket !== null) return;
    const socket = new WebSocket(this.url);
    this.socket = socket;
    socket.addEventListener("open", () => this.emitConnection(true));
    socket.addEventListener("message", (event) => {
      if (typeof event.data !== "string") return;
      try {
        const message = JSON.parse(event.data) as ServerMessage;
        if (message && typeof message.type === "string") this.emitMessage(message);
      } catch {
        this.emitMessage({
          type: "error",
          code: "invalid_server_message",
          message: "Host Bridge returned invalid JSON",
        });
      }
    });
    socket.addEventListener("close", () => {
      if (this.socket === socket) this.socket = null;
      this.emitConnection(false);
      if (!this.disposed) {
        this.reconnectTimer = window.setTimeout(() => this.connect(), 1000);
      }
    });
    socket.addEventListener("error", () => socket.close());
  }

  onMessage(listener: MessageListener): () => void {
    this.messageListeners.add(listener);
    return () => this.messageListeners.delete(listener);
  }

  onConnection(listener: ConnectionListener): () => void {
    this.connectionListeners.add(listener);
    return () => this.connectionListeners.delete(listener);
  }

  start(): void {
    this.send({ type: "qemu.start" });
  }

  stop(): void {
    this.send({ type: "qemu.stop" });
  }

  restart(): void {
    this.send({ type: "qemu.restart" });
  }

  sendInput(data: string): void {
    for (let offset = 0; offset < data.length; offset += 4096) {
      this.send({ type: "terminal.input", data: data.slice(offset, offset + 4096) });
    }
  }

  dispose(): void {
    this.disposed = true;
    if (this.reconnectTimer !== null) window.clearTimeout(this.reconnectTimer);
    this.socket?.close(1000, "terminal disposed");
    this.socket = null;
    this.messageListeners.clear();
    this.connectionListeners.clear();
  }

  private send(message: object): void {
    if (this.socket?.readyState === WebSocket.OPEN) {
      this.socket.send(JSON.stringify(message));
    }
  }

  private emitMessage(message: ServerMessage): void {
    for (const listener of this.messageListeners) listener(message);
  }

  private emitConnection(connected: boolean): void {
    for (const listener of this.connectionListeners) listener(connected);
  }
}
