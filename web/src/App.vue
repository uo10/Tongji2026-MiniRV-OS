<script setup lang="ts">
import { computed, markRaw, onBeforeUnmount, onMounted, ref } from "vue";

import BootTimeline from "./components/BootTimeline.vue";
import FileSystemBrowser from "./components/FileSystemBrowser.vue";
import ProcessMonitor from "./components/ProcessMonitor.vue";
import SyscallTrace from "./components/SyscallTrace.vue";
import SystemStatus from "./components/SystemStatus.vue";
import TerminalPanel from "./components/TerminalPanel.vue";
import { BridgeSocket, type QemuStatus } from "./services/websocket";

const bridge = markRaw(new BridgeSocket());
const connected = ref(false);
const qemuStatus = ref<QemuStatus>("stopped");
const qemuDetail = ref("");
const lastError = ref("");
const disposeListeners: Array<() => void> = [];

const sessionLabel = computed(() => {
  if (!connected.value) return "BRIDGE OFFLINE";
  return `QEMU ${qemuStatus.value.toUpperCase()}`;
});

onMounted(() => {
  disposeListeners.push(bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) qemuDetail.value = `reconnect attempt ${event.reconnectAttempt}`;
  }));
  disposeListeners.push(bridge.on("qemu", (message) => {
    qemuStatus.value = message.status;
    qemuDetail.value = message.pid
      ? `host pid ${message.pid}`
      : message.status === "exited"
        ? `exit ${message.exitCode ?? "?"}${message.signal ? ` / ${message.signal}` : ""}`
        : "";
    if (message.status === "starting") lastError.value = "";
  }));
  disposeListeners.push(bridge.on("error", (message) => {
    lastError.value = message.message;
  }));
  bridge.connect();
});
onBeforeUnmount(() => {
  disposeListeners.forEach((dispose) => dispose());
  bridge.dispose();
});
</script>

<template>
  <main class="page-shell">
    <header class="masthead">
      <div>
        <p class="eyebrow">RISC-V / REAL UART SESSION</p>
        <h1>MiniRV-OS Console</h1>
      </div>
      <div class="session-summary">
        <span :class="{ online: connected, failed: qemuStatus === 'exited' }">
          {{ sessionLabel }}
        </span>
        <small v-if="qemuDetail">{{ qemuDetail }}</small>
      </div>
    </header>
    <p class="chain">Browser → WebSocket → Host Bridge → QEMU → UART → /sh → syscall → FS</p>
    <aside v-if="lastError" class="global-error" role="alert">
      <strong>Host Bridge error</strong><span>{{ lastError }}</span>
    </aside>
    <section class="six-region-grid" aria-label="MiniRV-OS live teaching dashboard">
      <div class="region region-system" data-region="01"><SystemStatus :bridge="bridge" /></div>
      <div class="region region-terminal" data-region="02"><TerminalPanel :bridge="bridge" /></div>
      <div class="region region-boot" data-region="03"><BootTimeline :bridge="bridge" /></div>
      <div class="region region-process" data-region="04"><ProcessMonitor :bridge="bridge" /></div>
      <div class="region region-filesystem" data-region="05"><FileSystemBrowser :bridge="bridge" /></div>
      <div class="region region-syscall" data-region="06"><SyscallTrace :bridge="bridge" /></div>
    </section>
  </main>
</template>
