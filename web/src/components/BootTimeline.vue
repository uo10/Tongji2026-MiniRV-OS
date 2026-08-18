<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";

import { BridgeSocket, type BootStage } from "../services/websocket";

const props = defineProps<{ bridge: BridgeSocket }>();

const stages: Array<{ id: BootStage; label: string }> = [
  { id: "boot", label: "Boot" },
  { id: "memory", label: "Memory" },
  { id: "vm", label: "VM" },
  { id: "process", label: "Process" },
  { id: "interrupt_trap", label: "Interrupt / Trap" },
  { id: "filesystem", label: "Filesystem" },
  { id: "first_user", label: "First User" },
  { id: "shell", label: "Shell" },
];
const completed = ref<BootStage[]>([]);
const disposeListeners: Array<() => void> = [];
const latestStage = computed(() => completed.value.at(-1));

onMounted(() => {
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    if (message.status === "starting" || message.status === "stopped" || message.status === "exited") {
      completed.value = [];
    }
  }));
  disposeListeners.push(props.bridge.on("boot", (message) => {
    if (!completed.value.includes(message.stage)) {
      completed.value = [...completed.value, message.stage];
    }
  }));
  disposeListeners.push(props.bridge.on("connection", (event) => {
    if (!event.connected) completed.value = [];
  }));
});

onBeforeUnmount(() => disposeListeners.forEach((dispose) => dispose()));
</script>

<template>
  <article class="info-card boot-timeline">
    <header class="info-card-header">
      <div>
        <p class="section-kicker">REAL UART EVENTS</p>
        <h2>Boot Timeline</h2>
      </div>
      <span class="stage-count">{{ completed.length }} / {{ stages.length }}</span>
    </header>

    <ol class="timeline-list">
      <li
        v-for="(stage, index) in stages"
        :key="stage.id"
        :class="{
          reached: completed.includes(stage.id),
          current: latestStage === stage.id,
        }"
      >
        <span class="timeline-index">{{ String(index + 1).padStart(2, "0") }}</span>
        <span class="timeline-node" aria-hidden="true" />
        <span class="timeline-label">{{ stage.label }}</span>
      </li>
    </ol>
  </article>
</template>
