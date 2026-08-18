export const bootStages = [
  "boot",
  "memory",
  "vm",
  "process",
  "interrupt_trap",
  "filesystem",
  "first_user",
  "shell",
] as const;

export type BootStage = (typeof bootStages)[number];

export const processStates = [
  "RUNNABLE",
  "RUNNING",
  "SLEEPING",
  "ZOMBIE",
] as const;

export type ProcessState = (typeof processStates)[number];

export interface ProcessObservation {
  pid: number;
  ppid: number;
  state: ProcessState;
  hart: number | null;
}

export type SyscallPhase = "enter" | "complete";

export type KernelEvent =
  | { type: "boot"; stage: BootStage }
  | {
      type: "system";
      cpus: number;
      ticks: number;
      processes: number;
      total_pages: number;
      free_pages: number;
      used_pages: number;
    }
  | { type: "process_snapshot"; tick: number; processes: ProcessObservation[] }
  | {
      type: "syscall";
      phase: SyscallPhase;
      pid: number;
      id: number;
      ret?: number;
      tick: number;
    };

export type ParsedUartItem =
  | { type: "terminal"; data: string }
  | { type: "event"; event: KernelEvent };

const marker = "@@EVENT ";
const recordStart = "\x1e";
const recordEnd = "\x1f";
const knownBootStages = new Set<string>(bootStages);
const knownProcessStates = new Set<string>(processStates);

function isNonNegativeInteger(value: unknown): value is number {
  return typeof value === "number" && Number.isSafeInteger(value) && value >= 0;
}

function parseKernelEvent(payload: string): KernelEvent | null {
  let value: unknown;
  try {
    value = JSON.parse(payload);
  } catch {
    return null;
  }
  if (typeof value !== "object" || value === null || !("type" in value)) return null;
  const event = value as Record<string, unknown>;

  if (event.type === "boot" && typeof event.stage === "string") {
    if (!knownBootStages.has(event.stage)) return null;
    return { type: "boot", stage: event.stage as BootStage };
  }

  if (
    event.type === "system" &&
    isNonNegativeInteger(event.cpus) && event.cpus > 0 &&
    isNonNegativeInteger(event.ticks) &&
    isNonNegativeInteger(event.processes) &&
    isNonNegativeInteger(event.total_pages) && event.total_pages > 0 &&
    isNonNegativeInteger(event.free_pages) &&
    isNonNegativeInteger(event.used_pages) &&
    event.free_pages <= event.total_pages &&
    event.used_pages === event.total_pages - event.free_pages
  ) {
    return {
      type: "system",
      cpus: event.cpus,
      ticks: event.ticks,
      processes: event.processes,
      total_pages: event.total_pages,
      free_pages: event.free_pages,
      used_pages: event.used_pages,
    };
  }


  if (
    event.type === "process_snapshot" &&
    isNonNegativeInteger(event.tick) &&
    Array.isArray(event.processes) &&
    event.processes.length <= 64
  ) {
    const processes: ProcessObservation[] = [];
    const pids = new Set<number>();
    for (const item of event.processes) {
      if (typeof item !== "object" || item === null) return null;
      const process = item as Record<string, unknown>;
      if (
        !isNonNegativeInteger(process.pid) || process.pid === 0 ||
        !isNonNegativeInteger(process.ppid) ||
        typeof process.state !== "string" ||
        !knownProcessStates.has(process.state) ||
        !(process.hart === null || isNonNegativeInteger(process.hart)) ||
        (process.state === "RUNNING" ? process.hart === null : process.hart !== null) ||
        pids.has(process.pid)
      ) return null;
      pids.add(process.pid);
      processes.push({
        pid: process.pid,
        ppid: process.ppid,
        state: process.state as ProcessState,
        hart: process.hart,
      });
    }
    return { type: "process_snapshot", tick: event.tick, processes };
  }

  if (
    event.type === "syscall" &&
    (event.phase === "enter" || event.phase === "complete") &&
    isNonNegativeInteger(event.pid) && event.pid > 0 &&
    isNonNegativeInteger(event.id) && event.id > 0 &&
    isNonNegativeInteger(event.tick) &&
    (event.phase === "enter" ||
      (typeof event.ret === "number" && Number.isSafeInteger(event.ret)))
  ) {
    return event.phase === "complete"
      ? {
          type: "syscall",
          phase: "complete",
          pid: event.pid,
          id: event.id,
          ret: event.ret as number,
          tick: event.tick,
        }
      : {
          type: "syscall",
          phase: "enter",
          pid: event.pid,
          id: event.id,
          tick: event.tick,
        };
  }

  return null;
}

export class UartEventParser {
  private mode: "normal" | "event" = "normal";
  private buffer = "";

  push(chunk: string): ParsedUartItem[] {
    const items: ParsedUartItem[] = [];
    let terminal = "";
    const flushTerminal = (): void => {
      if (terminal.length > 0) {
        items.push({ type: "terminal", data: terminal });
        terminal = "";
      }
    };

    for (const character of chunk) {
      if (this.mode === "normal") {
        if (character === recordStart) {
          flushTerminal();
          this.mode = "event";
          this.buffer = "";
        } else {
          terminal += character;
        }
        continue;
      }

      if (character !== recordEnd) {
        this.buffer += character;
        continue;
      }

      const payload = this.buffer.startsWith(marker)
        ? this.buffer.slice(marker.length)
        : "";
      const event = payload.length > 0 ? parseKernelEvent(payload) : null;
      if (event === null) {
        terminal += `${recordStart}${this.buffer}${recordEnd}`;
      } else {
        flushTerminal();
        items.push({ type: "event", event });
      }
      this.mode = "normal";
      this.buffer = "";
    }

    flushTerminal();
    return items;
  }

  flush(): ParsedUartItem[] {
    const data = this.mode === "event" ? recordStart + this.buffer : "";
    this.mode = "normal";
    this.buffer = "";
    return data.length === 0 ? [] : [{ type: "terminal", data }];
  }

  reset(): void {
    this.mode = "normal";
    this.buffer = "";
  }
}
