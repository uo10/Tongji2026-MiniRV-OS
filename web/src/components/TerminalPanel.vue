<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";
import { FitAddon } from "@xterm/addon-fit";
import { Terminal } from "@xterm/xterm";
import "@xterm/xterm/css/xterm.css";

import { BridgeSocket, type QemuStatus } from "../services/websocket";

const props = defineProps<{ bridge: BridgeSocket }>();

const terminalElement = ref<HTMLElement | null>(null);
const connected = ref(false);
const qemuStatus = ref<QemuStatus>("stopped");
const processDetail = ref("");

let terminal: Terminal | null = null;
let fitAddon: FitAddon | null = null;
let resizeObserver: ResizeObserver | null = null;
const disposeListeners: Array<() => void> = [];
let disposeTerminalInput: (() => void) | null = null;

const canStart = computed(
  () => connected.value && (qemuStatus.value === "stopped" || qemuStatus.value === "exited"),
);
const canStop = computed(
  () => connected.value && (qemuStatus.value === "running" || qemuStatus.value === "starting"),
);
const canRestart = computed(() => connected.value && qemuStatus.value === "running");

onMounted(() => {
  if (terminalElement.value === null) return;

  terminal = new Terminal({
    cursorBlink: true,
    cursorStyle: "block",
    convertEol: false,
    fontFamily: '"IBM Plex Mono", "Cascadia Code", monospace',
    fontSize: 14,
    lineHeight: 1.25,
    scrollback: 5000,
    theme: {
      background: "#07110f",
      foreground: "#d6f5df",
      cursor: "#67f59a",
      cursorAccent: "#07110f",
      selectionBackground: "#285f45",
      black: "#07110f",
      brightBlack: "#52655b",
      green: "#67f59a",
      brightGreen: "#a8ffc4",
      cyan: "#67dfcf",
      brightCyan: "#adfff4",
      red: "#ff726f",
      brightRed: "#ff9c99",
      yellow: "#e8c86c",
      brightYellow: "#ffe49b",
      white: "#d6f5df",
      brightWhite: "#ffffff",
    },
  });
  fitAddon = new FitAddon();
  terminal.loadAddon(fitAddon);
  terminal.open(terminalElement.value);
  fitAddon.fit();
  terminal.writeln("\x1b[2mConnecting to MiniRV-OS Host Bridge…\x1b[0m");

  disposeListeners.push(props.bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) {
      processDetail.value = `bridge offline · retry ${event.reconnectAttempt}`;
      terminal?.writeln("\r\n\x1b[33m[Host Bridge] Connection lost; retrying…\x1b[0m");
    }
  }));
  disposeListeners.push(props.bridge.on("terminal", (message) => terminal?.write(message.data)));
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    qemuStatus.value = message.status;
    processDetail.value = message.pid
        ? `pid ${message.pid}`
        : message.status === "exited"
          ? `exit ${message.exitCode ?? "?"}${message.signal ? ` / ${message.signal}` : ""}`
          : "";
    if (message.status === "exited") {
      terminal?.writeln("\r\n\x1b[31m[Host Bridge] QEMU exited unexpectedly.\x1b[0m");
    }
  }));
  disposeListeners.push(props.bridge.on("error", (message) => {
    terminal?.writeln(`\r\n\x1b[31m[Host Bridge] ${message.message}\x1b[0m`);
  }));
  const inputDisposable = terminal.onData((data) => {
    if (qemuStatus.value === "running") props.bridge.sendInput(data);
  });
  disposeTerminalInput = () => inputDisposable.dispose();

  resizeObserver = new ResizeObserver(() => fitAddon?.fit());
  resizeObserver.observe(terminalElement.value);
});

onBeforeUnmount(() => {
  resizeObserver?.disconnect();
  disposeTerminalInput?.();
  disposeListeners.forEach((dispose) => dispose());
  terminal?.dispose();
});

function start(): void {
  terminal?.clear();
  props.bridge.start();
  terminal?.focus();
}

function stop(): void {
  props.bridge.stop();
}

function restart(): void {
  terminal?.clear();
  props.bridge.restart();
  terminal?.focus();
}
</script>

<template>
  <section class="terminal-card">
    <div class="toolbar">
      <div class="status-cluster">
        <span class="connection-light" :class="{ online: connected }" aria-hidden="true" />
        <span>{{ connected ? "BRIDGE ONLINE" : "BRIDGE OFFLINE" }}</span>
        <span class="divider">/</span>
        <span class="qemu-state">QEMU {{ qemuStatus.toUpperCase() }}</span>
        <span v-if="processDetail" class="process-detail">{{ processDetail }}</span>
      </div>
      <div class="actions">
        <button type="button" :disabled="!canStart" @click="start">Start</button>
        <button type="button" :disabled="!canStop" @click="stop">Stop</button>
        <button type="button" :disabled="!canRestart" @click="restart">Restart</button>
      </div>
    </div>
    <div ref="terminalElement" class="terminal-host" aria-label="MiniRV-OS serial terminal" />
    <footer>
      <span>REAL SERIAL · CPUS=1 · 128M</span>
      <span>Input is forwarded unchanged to QEMU stdin</span>
    </footer>
  </section>
</template>
