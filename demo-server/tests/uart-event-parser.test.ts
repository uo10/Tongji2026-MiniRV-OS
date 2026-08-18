import assert from "node:assert/strict";
import test from "node:test";

import { UartEventParser } from "../src/observability/UartEventParser.js";

test("extracts chunked boot and real system events without forwarding markers", () => {
  const parser = new UartEventParser();
  const items = [
    ...parser.push("[INFO] boot\r\n\x1e@@EV"),
    ...parser.push("ENT {\"type\":\"boot\",\"stage\":\"memory\"}\x1f$ "),
    ...parser.push(
      "\x1e@@EVENT {\"type\":\"system\",\"cpus\":1,"
      + "\"ticks\":100,\"processes\":2,\"total_pages\":32768,"
      + "\"free_pages\":32000,\"used_pages\":768}\x1f",
    ),
  ];

  assert.deepEqual(items, [
    { type: "terminal", data: "[INFO] boot\r\n" },
    { type: "event", event: { type: "boot", stage: "memory" } },
    { type: "terminal", data: "$ " },
    {
      type: "event",
      event: {
        type: "system",
        cpus: 1,
        ticks: 100,
        processes: 2,
        total_pages: 32768,
        free_pages: 32000,
        used_pages: 768,
      },
    },
  ]);
});

test("preserves malformed and unknown event lines as ordinary terminal output", () => {
  const parser = new UartEventParser();
  assert.deepEqual(parser.push("\x1e@@EVENT {bad}\x1fnext\r\n"), [
    { type: "terminal", data: "\x1e@@EVENT {bad}\x1fnext\r\n" },
  ]);
  assert.deepEqual(parser.push("\x1e@@EVENT {\"type\":\"boot\",\"stage\":\"made_up\"}\x1f"), [
    { type: "terminal", data: "\x1e@@EVENT {\"type\":\"boot\",\"stage\":\"made_up\"}\x1f" },
  ]);
});

test("streams normal prompts immediately and flushes incomplete candidates", () => {
  const parser = new UartEventParser();
  assert.deepEqual(parser.push("$ "), [{ type: "terminal", data: "$ " }]);
  assert.deepEqual(parser.push("\x1e@@EV"), []);
  assert.deepEqual(parser.flush(), [{ type: "terminal", data: "\x1e@@EV" }]);
});

test("parses real process snapshots and syscall events", () => {
  const parser = new UartEventParser();
  const items = parser.push(
    "\x1e@@EVENT {\"type\":\"process_snapshot\",\"tick\":126,"
    + "\"processes\":[{\"pid\":1,\"ppid\":0,\"state\":\"SLEEPING\",\"hart\":null},"
    + "{\"pid\":3,\"ppid\":1,\"state\":\"RUNNING\",\"hart\":0}]}\x1f"
    + "\x1e@@EVENT {\"type\":\"syscall\",\"phase\":\"complete\","
    + "\"pid\":3,\"id\":7,\"ret\":4,\"tick\":126}\x1f",
  );

  assert.deepEqual(items, [
    {
      type: "event",
      event: {
        type: "process_snapshot",
        tick: 126,
        processes: [
          { pid: 1, ppid: 0, state: "SLEEPING", hart: null },
          { pid: 3, ppid: 1, state: "RUNNING", hart: 0 },
        ],
      },
    },
    {
      type: "event",
      event: { type: "syscall", phase: "complete", pid: 3, id: 7, ret: 4, tick: 126 },
    },
  ]);
});
