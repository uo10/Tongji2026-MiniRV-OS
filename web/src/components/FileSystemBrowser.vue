<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref } from "vue";

import {
  BridgeSocket,
  type FsEntryDetail,
  type FsImageSnapshot,
  type FsTreeEntry,
} from "../services/websocket";

interface TreeRow { node: FsTreeEntry; depth: number }

const props = defineProps<{ bridge: BridgeSocket }>();
const snapshot = ref<FsImageSnapshot | null>(null);
const selected = ref<FsTreeEntry | null>(null);
const detail = ref<FsEntryDetail | null>(null);
const expanded = ref(new Set<number>());
const loading = ref(false);
const error = ref("");
const connected = ref(false);
const disposeListeners: Array<() => void> = [];

const rows = computed<TreeRow[]>(() => {
  if (snapshot.value === null) return [];
  const result: TreeRow[] = [];
  const visit = (node: FsTreeEntry, depth: number): void => {
    result.push({ node, depth });
    if (node.type === "directory" && expanded.value.has(node.inode)) {
      for (const child of node.children ?? []) visit(child, depth + 1);
    }
  };
  visit(snapshot.value.root, 0);
  return result;
});
const displayed = computed<FsTreeEntry | FsEntryDetail | null>(() => {
  if (selected.value === null) return null;
  if (detail.value?.inode !== selected.value.inode) return selected.value;
  return { ...selected.value, ...detail.value, name: selected.value.name, path: selected.value.path };
});

onMounted(() => {
  disposeListeners.push(props.bridge.on("connection", (event) => {
    connected.value = event.connected;
    if (!event.connected) {
      snapshot.value = null;
      selected.value = null;
      detail.value = null;
      expanded.value = new Set();
      loading.value = false;
      error.value = "Host Bridge disconnected; waiting to reconnect.";
    }
  }));
  disposeListeners.push(props.bridge.on("qemu", (message) => {
    if (message.status === "starting") {
      snapshot.value = null;
      selected.value = null;
      detail.value = null;
      expanded.value = new Set();
    }
  }));
  disposeListeners.push(props.bridge.on("filesystem", (message) => {
    if (message.type === "fs.snapshot") {
      snapshot.value = message.snapshot;
      loading.value = false;
      error.value = "";
      const directories = new Set<number>();
      const collect = (node: FsTreeEntry): void => {
        if (node.type !== "directory") return;
        directories.add(node.inode);
        for (const child of node.children ?? []) collect(child);
      };
      collect(message.snapshot.root);
      expanded.value = directories;
      selected.value = message.snapshot.root;
      detail.value = null;
      props.bridge.readFsEntry(message.snapshot.root.inode);
      return;
    }
    if (message.type === "fs.entry") {
      if (selected.value?.inode === message.entry.inode) detail.value = message.entry;
      return;
    }
    if (message.type === "fs.error") {
      loading.value = false;
      error.value = message.code === "busy"
        ? "fs.img is changing; wait for the transaction to finish and refresh again."
        : message.message;
    }
  }));
});

onBeforeUnmount(() => disposeListeners.forEach((dispose) => dispose()));

function refresh(): void {
  loading.value = true;
  error.value = "";
  props.bridge.refreshFs();
}

function selectNode(node: FsTreeEntry): void {
  selected.value = node;
  detail.value = null;
  props.bridge.readFsEntry(node.inode);
}

function toggle(node: FsTreeEntry): void {
  if (node.type !== "directory") return;
  const next = new Set(expanded.value);
  if (next.has(node.inode)) next.delete(node.inode); else next.add(node.inode);
  expanded.value = next;
}

function formatBytes(value: number): string {
  return `${value.toLocaleString("en-US")} B`;
}
</script>

<template>
  <article class="info-card fs-browser">
    <header class="info-card-header compact-header">
      <div>
        <p class="section-kicker">READ-ONLY DISK IMAGE</p>
        <h2>File System Browser</h2>
      </div>
      <button class="refresh-button" :disabled="loading || !connected" @click="refresh">
        {{ loading ? "READING…" : "REFRESH FS.IMG" }}
      </button>
    </header>

    <div v-if="snapshot" class="fs-source-bar">
      <span>{{ snapshot.source }}</span>
      <span>FORMAT {{ snapshot.superblock.formatVersion }}</span>
      <span>{{ snapshot.superblock.totalBlocks }} × {{ snapshot.superblock.blockSize }} B</span>
      <span>JOURNAL {{ snapshot.superblock.journalStart }}–{{ snapshot.superblock.journalStart + snapshot.superblock.journalBlocks - 1 }}</span>
    </div>
    <p v-if="error" class="fs-error">{{ error }}</p>

    <div class="fs-browser-grid">
      <div class="fs-tree" role="tree" aria-label="fs.img directory tree">
        <button
          v-for="row in rows"
          :key="`${row.node.path}-${row.node.inode}`"
          class="fs-tree-row"
          :class="{ selected: selected?.inode === row.node.inode }"
          :style="{ paddingLeft: `${10 + row.depth * 18}px` }"
          role="treeitem"
          @click="selectNode(row.node)"
        >
          <span class="tree-toggle" @click.stop="toggle(row.node)">
            {{ row.node.type === "directory" ? (expanded.has(row.node.inode) ? "▾" : "▸") : "·" }}
          </span>
          <span class="tree-kind">{{ row.node.type === "directory" ? "DIR" : row.node.type === "file" ? "FILE" : "DEV" }}</span>
          <span class="tree-name">{{ row.node.name }}</span>
          <span class="tree-inode">#{{ row.node.inode }}</span>
        </button>
        <div v-if="snapshot === null" class="fs-placeholder">Click refresh to read the real QEMU fs.img</div>
      </div>

      <section class="fs-detail">
        <template v-if="displayed">
          <div class="fs-detail-title">
            <div><span>{{ displayed.type }}</span><strong>{{ displayed.path }}</strong></div>
            <span>INODE {{ displayed.inode }}</span>
          </div>
          <dl class="fs-metadata">
            <div><dt>Type</dt><dd>{{ displayed.type }}</dd></div>
            <div><dt>Size</dt><dd>{{ formatBytes(displayed.size) }}</dd></div>
            <div><dt>Data blocks</dt><dd>{{ displayed.dataBlocks.join(", ") || "none" }}</dd></div>
          </dl>
          <div v-if="displayed.type === 'directory'" class="directory-entries">
            <p>DIRECTORY ENTRIES</p>
            <span v-for="child in displayed.children ?? []" :key="child.inode">
              {{ child.name }} <small>#{{ child.inode }}</small>
            </span>
            <span v-if="(displayed.children?.length ?? 0) === 0">empty</span>
          </div>
          <div v-else-if="displayed.type === 'file'" class="file-content">
            <p>CONTENT · {{ detail?.contentEncoding?.toUpperCase() ?? "READING" }}</p>
            <pre>{{ detail?.content ?? "Reading inode data…" }}</pre>
          </div>
        </template>
        <div v-else class="fs-placeholder">Select a real inode from the image</div>
      </section>
    </div>
  </article>
</template>
