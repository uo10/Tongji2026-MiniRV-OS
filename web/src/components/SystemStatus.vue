<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";

import { BridgeSocket, type QemuStatus } from "../services/websocket";

const props = defineProps<{ bridge: BridgeSocket }>();

const qemuStatus = ref<QemuStatus>("stopped");
const connected = ref(false);
const system = ref<{
  cpus: number;
  ticks: number;
  processes: number;
  totalPages: number;
  freePages: number;
  usedPages: number;
} | null>(null);
const disposeListeners: Array<() => void> = [];

const runningLabel = computed(() => {
  if (!connected.value) return "DISCONNECTED";
  if (qemuStatus.value === "running" && system.value !== null) return "RUNNING";
  if (qemuStatus.value === "running" || qemuStatus.value === "starting") return "BOOTING";
  return qemuStatus.value.toUpperCase();
});
const usagePercent = computed(() => {
  if (system.value === null || system.value.totalPages === 0) return null;
  return (system.value.usedPages * 100) / system.value.totalPages;
});

onMounted(() => {
  disposeListeners.push(props.bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) system.value = null;
  }));
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    qemuStatus.value = message.status;
    if (message.status === "starting" || message.status === "stopped" || message.status === "exited") {
      system.value = null;
    }
  }));
  disposeListeners.push(props.bridge.on("system", (message) => {
    system.value = {
      cpus: message.cpus,
      ticks: message.ticks,
      processes: message.processes,
      totalPages: message.totalPages,
      freePages: message.freePages,
      usedPages: message.usedPages,
    };
  }));
});

onBeforeUnmount(() => disposeListeners.forEach((dispose) => dispose()));

function valueOrDash(value: number | undefined): string {
  return value === undefined ? "—" : value.toLocaleString("en-US");
}
</script>

<template>
  <article class="info-card system-status">
    <header class="info-card-header">
      <div>
        <p class="section-kicker">LIVE KERNEL COUNTERS</p>
        <h2>System Status</h2>
      </div>
      <span class="runtime-badge" :class="{ live: runningLabel === 'RUNNING' }">
        {{ runningLabel }}
      </span>
    </header>

    <div class="metrics-grid">
      <div class="metric"><span>CPU</span><strong>{{ valueOrDash(system?.cpus) }}</strong></div>
      <div class="metric"><span>Tick</span><strong>{{ valueOrDash(system?.ticks) }}</strong></div>
      <div class="metric"><span>Processes</span><strong>{{ valueOrDash(system?.processes) }}</strong></div>
      <div class="metric"><span>Total pages</span><strong>{{ valueOrDash(system?.totalPages) }}</strong></div>
      <div class="metric"><span>Free pages</span><strong>{{ valueOrDash(system?.freePages) }}</strong></div>
      <div class="metric"><span>Used pages</span><strong>{{ valueOrDash(system?.usedPages) }}</strong></div>
    </div>

    <div class="memory-meter">
      <div class="memory-meter-label">
        <span>Memory usage</span>
        <strong>{{ usagePercent === null ? "—" : `${usagePercent.toFixed(2)}%` }}</strong>
      </div>
      <div class="memory-meter-track" aria-hidden="true">
        <span :style="{ width: `${usagePercent ?? 0}%` }" />
      </div>
    </div>
  </article>
</template>
