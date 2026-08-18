export type QemuStatus =
  | "stopped"
  | "starting"
  | "running"
  | "stopping"
  | "exited";

export type BootStage =
  | "boot"
  | "memory"
  | "vm"
  | "process"
  | "interrupt_trap"
  | "filesystem"
  | "first_user"
  | "shell";

export type ProcessState = "RUNNABLE" | "RUNNING" | "SLEEPING" | "ZOMBIE";

export interface ProcessObservation {
  pid: number;
  ppid: number;
  state: ProcessState;
  hart: number | null;
}

export type FsEntryType = "directory" | "file" | "device";

export interface FsTreeEntry {
  name: string;
  path: string;
  inode: number;
  type: FsEntryType;
  size: number;
  dataBlocks: number[];
  children?: FsTreeEntry[];
}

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

export type ServerMessage =
  | {
      type: "qemu.status";
      status: QemuStatus;
      pid?: number;
      exitCode?: number | null;
      signal?: string | null;
    }
  | { type: "terminal.output"; stream: "stdout" | "stderr"; data: string }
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
      phase: "enter" | "complete";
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

export interface ConnectionEvent {
  connected: boolean;
  reconnectAttempt: number;
  retryInMs?: number;
}

export interface BridgeEventMap {
  terminal: Extract<ServerMessage, { type: "terminal.output" }>;
  boot: Extract<ServerMessage, { type: "boot.stage" }>;
  system: Extract<ServerMessage, { type: "system.status" }>;
  process: Extract<ServerMessage, { type: "process.snapshot" }>;
  syscall: Extract<ServerMessage, { type: "syscall.trace" }>;
  qemu: Extract<ServerMessage, { type: "qemu.status" }>;
  filesystem: Extract<ServerMessage, { type: "fs.snapshot" | "fs.entry" | "fs.error" }>;
  error: Extract<ServerMessage, { type: "error" }>;
  connection: ConnectionEvent;
}

export type BridgeEventChannel = keyof BridgeEventMap;

export class BridgeEventDispatcher {
  private readonly listeners = new Map<
    BridgeEventChannel,
    Set<(event: never) => void>
  >();

  on<Channel extends BridgeEventChannel>(
    channel: Channel,
    listener: (event: BridgeEventMap[Channel]) => void,
  ): () => void {
    let listeners = this.listeners.get(channel);
    if (listeners === undefined) {
      listeners = new Set();
      this.listeners.set(channel, listeners);
    }
    listeners.add(listener as (event: never) => void);
    return () => listeners?.delete(listener as (event: never) => void);
  }

  dispatch(message: ServerMessage): void {
    switch (message.type) {
      case "terminal.output": this.emit("terminal", message); break;
      case "boot.stage": this.emit("boot", message); break;
      case "system.status": this.emit("system", message); break;
      case "process.snapshot": this.emit("process", message); break;
      case "syscall.trace": this.emit("syscall", message); break;
      case "qemu.status": this.emit("qemu", message); break;
      case "fs.snapshot":
      case "fs.entry":
      case "fs.error": this.emit("filesystem", message); break;
      case "error": this.emit("error", message); break;
    }
  }

  dispatchConnection(event: ConnectionEvent): void {
    this.emit("connection", event);
  }

  clear(): void {
    this.listeners.clear();
  }

  private emit<Channel extends BridgeEventChannel>(
    channel: Channel,
    event: BridgeEventMap[Channel],
  ): void {
    for (const listener of this.listeners.get(channel) ?? []) {
      listener(event as never);
    }
  }
}

function defaultBridgeUrl(): string {
  const configured = import.meta.env.VITE_BRIDGE_URL;
  if (configured) return configured;
  return `ws://${window.location.hostname || "127.0.0.1"}:8080/ws`;
}

export class BridgeSocket {
  private socket: WebSocket | null = null;
  private reconnectTimer: number | null = null;
  private reconnectAttempt = 0;
  private disposed = false;
  readonly events = new BridgeEventDispatcher();

  constructor(private readonly url = defaultBridgeUrl()) {}

  connect(): void {
    if (this.disposed || this.socket !== null) return;
    const socket = new WebSocket(this.url);
    this.socket = socket;
    socket.addEventListener("open", () => {
      this.reconnectAttempt = 0;
      this.events.dispatchConnection({ connected: true, reconnectAttempt: 0 });
      this.send({ type: "state.refresh" });
    });
    socket.addEventListener("message", (event) => {
      if (typeof event.data !== "string") return;
      try {
        const message = JSON.parse(event.data) as ServerMessage;
        if (message && typeof message.type === "string") this.events.dispatch(message);
      } catch {
        this.events.dispatch({
          type: "error",
          code: "invalid_server_message",
          message: "Host Bridge returned invalid JSON",
        });
      }
    });
    socket.addEventListener("close", () => {
      if (this.socket === socket) this.socket = null;
      this.reconnectAttempt += 1;
      this.events.dispatchConnection({
        connected: false,
        reconnectAttempt: this.reconnectAttempt,
        retryInMs: this.disposed ? undefined : 1000,
      });
      if (!this.disposed) {
        this.reconnectTimer = window.setTimeout(() => this.connect(), 1000);
      }
    });
    socket.addEventListener("error", () => socket.close());
  }

  on<Channel extends BridgeEventChannel>(
    channel: Channel,
    listener: (event: BridgeEventMap[Channel]) => void,
  ): () => void {
    return this.events.on(channel, listener);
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

  refreshFs(): void {
    this.send({ type: "fs.refresh" });
  }

  readFsEntry(inode: number): void {
    this.send({ type: "fs.read", inode });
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
    this.events.clear();
  }

  private send(message: object): void {
    if (this.socket?.readyState === WebSocket.OPEN) {
      this.socket.send(JSON.stringify(message));
    }
  }

}
