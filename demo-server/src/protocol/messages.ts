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
  | { type: "error"; code: string; message: string };

const actionTypes = new Set([
  "qemu.start",
  "qemu.stop",
  "qemu.restart",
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

  throw new Error(`unsupported message type: ${candidate.type}`);
}
