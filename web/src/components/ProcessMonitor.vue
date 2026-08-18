<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";

import {
  BridgeSocket,
  type ProcessObservation,
  type QemuStatus,
} from "../services/websocket";

const props = defineProps<{ bridge: BridgeSocket }>();
const processes = ref<ProcessObservation[]>([]);
const snapshotTick = ref<number | null>(null);
const connected = ref(false);
const qemuStatus = ref<QemuStatus>("stopped");
const disposeListeners: Array<() => void> = [];

onMounted(() => {
  disposeListeners.push(props.bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) {
      processes.value = [];
      snapshotTick.value = null;
    }
  }));
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    qemuStatus.value = message.status;
    if (message.status === "starting" || message.status === "stopped" || message.status === "exited") {
      processes.value = [];
      snapshotTick.value = null;
    }
  }));
  disposeListeners.push(props.bridge.on("process", (message) => {
    processes.value = message.processes;
    snapshotTick.value = message.tick;
  }));
});

onBeforeUnmount(() => disposeListeners.forEach((dispose) => dispose()));

function emptyLabel(): string {
  if (!connected.value) return "Host Bridge disconnected";
  if (qemuStatus.value === "stopped") return "Start QEMU to observe the process table";
  if (qemuStatus.value === "exited") return "QEMU exited; no live process table";
  return "Waiting for a real kernel snapshot";
}
</script>

<template>
  <article class="info-card monitor-card">
    <header class="info-card-header compact-header">
      <div>
        <p class="section-kicker">LOCKED PROCESS TABLE SNAPSHOT</p>
        <h2>Process Monitor</h2>
      </div>
      <span class="stage-count">TICK {{ snapshotTick ?? "—" }}</span>
    </header>
    <div class="table-scroll">
      <table class="data-table">
        <thead><tr><th>PID</th><th>PPID</th><th>STATE</th><th>HART</th></tr></thead>
        <tbody>
          <tr v-for="process in processes" :key="process.pid">
            <td>{{ process.pid }}</td><td>{{ process.ppid }}</td>
            <td><span class="state-chip" :data-state="process.state">{{ process.state }}</span></td>
            <td>{{ process.hart ?? "—" }}</td>
          </tr>
          <tr v-if="processes.length === 0"><td class="empty-row" colspan="4">{{ emptyLabel() }}</td></tr>
        </tbody>
      </table>
    </div>
  </article>
</template>
