<script setup lang="ts">
import TerminalPanel from "./components/TerminalPanel.vue";
</script>

<template>
  <main class="page-shell">
    <header class="masthead">
      <div>
        <p class="eyebrow">RISC-V / REAL UART SESSION</p>
        <h1>MiniRV-OS Console</h1>
      </div>
      <p class="chain">Browser → WebSocket → QEMU → UART → /sh</p>
    </header>
    <TerminalPanel />
  </main>
</template>
