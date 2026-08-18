<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";

import { BridgeSocket, type QemuStatus, type ServerMessage } from "../services/websocket";

type Trace = Extract<ServerMessage, { type: "syscall.trace" }>;
const traceLimit = 120;
const props = defineProps<{ bridge: BridgeSocket }>();
const traces = ref<Trace[]>([]);
const connected = ref(false);
const qemuStatus = ref<QemuStatus>("stopped");
const disposeListeners: Array<() => void> = [];

onMounted(() => {
  disposeListeners.push(props.bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) traces.value = [];
  }));
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    qemuStatus.value = message.status;
    if (message.status === "starting" || message.status === "stopped" || message.status === "exited") {
      traces.value = [];
    }
  }));
  disposeListeners.push(props.bridge.on("syscall", (message) => {
    traces.value = [...traces.value, message].slice(-traceLimit);
  }));
});

onBeforeUnmount(() => disposeListeners.forEach((dispose) => dispose()));

function emptyLabel(): string {
  if (!connected.value) return "Host Bridge disconnected";
  if (qemuStatus.value === "stopped") return "Start QEMU, then run a Shell command";
  if (qemuStatus.value === "exited") return "QEMU exited; trace history was cleared";
  return "Run a Shell command to capture real syscalls";
}
</script>

<template>
  <article class="info-card monitor-card">
    <header class="info-card-header compact-header">
      <div>
        <p class="section-kicker">REAL SYSCALL DISPATCH</p>
        <h2>Syscall Trace</h2>
      </div>
      <span class="stage-count">{{ traces.length }} EVENTS</span>
    </header>
    <div class="trace-scroll">
      <div v-if="traces.length === 0" class="trace-empty">{{ emptyLabel() }}</div>
      <div v-for="(trace, index) in [...traces].reverse()" :key="`${trace.tick}-${trace.pid}-${trace.id}-${index}`" class="trace-row">
        <span class="trace-tick">{{ trace.tick }}</span>
        <span class="trace-pid">PID {{ trace.pid }}</span>
        <strong>{{ trace.name }}</strong><span class="trace-id">#{{ trace.id }}</span>
        <span class="trace-ret">{{ trace.phase === "enter" ? "ENTER" : `RET ${trace.ret}` }}</span>
      </div>
    </div>
  </article>
</template>
