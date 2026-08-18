#include "include/observability.h"
#include "../kernel/core/interrupt/interrupt_internal.h"
#include "../kernel/core/klog/klog_internal.h"
#include "../kernel/core/process/process_internal.h"
#include "../kernel/core/sync/sync_internal.h"
#include "../kernel/include/api/core/memory.h"
#include "../kernel/include/api/core/process.h"
#include "../user/include/syscall_ids.h"

#define OBSERVABILITY_SYSTEM_TICK_INTERVAL 100ULL
#define OBSERVABILITY_PROCESS_EVENT_CAPACITY 8192U
#define OBSERVABILITY_SYSCALL_RING_CAPACITY 256U
#define OBSERVABILITY_SYSCALL_BATCH_CAPACITY 64U
#define OBSERVABILITY_SYSCALL_QUIET_TICKS 10ULL

struct syscall_observation {
  u64 tick;
  u64 syscall_id;
  i64 return_value;
  process_id_t pid;
  u32 completed;
};

static u64 last_system_event_tick;
static struct process_observation process_observations[
    MINIRV_PROCESS_TABLE_CAPACITY];
static char process_event[OBSERVABILITY_PROCESS_EVENT_CAPACITY];
static struct spinlock syscall_observation_lock;
static struct syscall_observation syscall_ring[
    OBSERVABILITY_SYSCALL_RING_CAPACITY];
static struct syscall_observation syscall_batch[
    OBSERVABILITY_SYSCALL_BATCH_CAPACITY];
static u32 syscall_ring_start;
static u32 syscall_ring_count;
static u64 last_syscall_tick;

void boot_observability_system_init(void)
{
  spinlock_init(&syscall_observation_lock,
                "observability-syscall");
  syscall_ring_start = 0;
  syscall_ring_count = 0;
  last_syscall_tick = 0;
}

static usize append_text(
    usize offset,
    const char *text)
{
  while (*text != '\0' &&
         offset + 1 < OBSERVABILITY_PROCESS_EVENT_CAPACITY) {
    process_event[offset++] = *text++;
  }
  process_event[offset] = '\0';
  return offset;
}

static usize append_unsigned(
    usize offset,
    u64 value)
{
  char digits[20];
  usize count = 0;

  do {
    digits[count++] = (char)('0' + value % 10);
    value /= 10;
  } while (value != 0 && count < sizeof(digits));

  while (count > 0 &&
         offset + 1 < OBSERVABILITY_PROCESS_EVENT_CAPACITY) {
    process_event[offset++] = digits[--count];
  }
  process_event[offset] = '\0';
  return offset;
}

static const char *process_state_name(
    enum process_state state)
{
  switch (state) {
    case PROCESS_RUNNABLE: return "RUNNABLE";
    case PROCESS_RUNNING: return "RUNNING";
    case PROCESS_SLEEPING: return "SLEEPING";
    case PROCESS_ZOMBIE: return "ZOMBIE";
    default: return (const char *)0;
  }
}

static void emit_process_snapshot(u64 ticks)
{
  u32 count = process_observation_snapshot(
      process_observations,
      MINIRV_PROCESS_TABLE_CAPACITY);
  usize offset = 0;
  u32 index;

  offset = append_text(offset,
      "{\"type\":\"process_snapshot\",\"tick\":");
  offset = append_unsigned(offset, ticks);
  offset = append_text(offset, ",\"processes\":[");
  for (index = 0; index < count; ++index) {
    struct process_observation *observation =
        &process_observations[index];
    const char *state = process_state_name(observation->state);

    if (index != 0) {
      offset = append_text(offset, ",");
    }
    offset = append_text(offset, "{\"pid\":");
    offset = append_unsigned(offset, (u64)observation->id);
    offset = append_text(offset, ",\"ppid\":");
    offset = append_unsigned(offset, (u64)observation->parent_id);
    offset = append_text(offset, ",\"state\":\"");
    offset = append_text(offset, state);
    offset = append_text(offset, "\",\"hart\":");
    if (observation->state == PROCESS_RUNNING &&
        observation->running_hart != MINIRV_PROCESS_NO_HART) {
      offset = append_unsigned(offset,
          observation->running_hart);
    } else {
      offset = append_text(offset, "null");
    }
    offset = append_text(offset, "}");
  }
  (void)append_text(offset, "]}");
  klog_event("%s", process_event);
}

static int syscall_is_traced(u64 syscall_id)
{
  return (syscall_id >= MINIRV_SYS_FORK &&
          syscall_id <= MINIRV_SYS_FSTAT) ||
      syscall_id == MINIRV_SYS_KILL ||
      syscall_id == MINIRV_SYS_READDIR;
}

static void emit_pending_syscalls(u64 ticks)
{
  u32 batch_count = 0;
  u32 index;

  spinlock_acquire(&syscall_observation_lock);
  if (syscall_ring_count != 0 &&
      ticks - last_syscall_tick >=
          OBSERVABILITY_SYSCALL_QUIET_TICKS) {
    batch_count = syscall_ring_count;
    if (batch_count > OBSERVABILITY_SYSCALL_BATCH_CAPACITY) {
      batch_count = OBSERVABILITY_SYSCALL_BATCH_CAPACITY;
    }
    for (index = 0; index < batch_count; ++index) {
      syscall_batch[index] = syscall_ring[
          (syscall_ring_start + index) %
          OBSERVABILITY_SYSCALL_RING_CAPACITY];
    }
    syscall_ring_start =
        (syscall_ring_start + batch_count) %
        OBSERVABILITY_SYSCALL_RING_CAPACITY;
    syscall_ring_count -= batch_count;
  }
  spinlock_release(&syscall_observation_lock);

  for (index = 0; index < batch_count; ++index) {
    struct syscall_observation *observation =
        &syscall_batch[index];
    if (observation->completed != 0) {
      klog_event(
          "{\"type\":\"syscall\",\"phase\":\"complete\","
          "\"pid\":%d,\"id\":%llu,\"ret\":%lld,\"tick\":%llu}",
          observation->pid,
          (unsigned long long)observation->syscall_id,
          (long long)observation->return_value,
          (unsigned long long)observation->tick);
    } else {
      klog_event(
          "{\"type\":\"syscall\",\"phase\":\"enter\","
          "\"pid\":%d,\"id\":%llu,\"tick\":%llu}",
          observation->pid,
          (unsigned long long)observation->syscall_id,
          (unsigned long long)observation->tick);
    }
  }
}

void boot_observability_emit_syscall(
    u64 syscall_id,
    int completed,
    i64 return_value)
{
  struct syscall_observation observation;
  u32 insert_index;

  if (!syscall_is_traced(syscall_id) ||
      (!completed &&
       syscall_id != MINIRV_SYS_EXEC &&
       syscall_id != MINIRV_SYS_EXIT)) {
    return;
  }

  observation.pid = process_current_id();
  observation.syscall_id = syscall_id;
  observation.completed = completed != 0;
  observation.return_value = return_value;
  observation.tick = interrupt_timer_ticks(0);

  spinlock_acquire(&syscall_observation_lock);
  if (syscall_ring_count == OBSERVABILITY_SYSCALL_RING_CAPACITY) {
    syscall_ring_start = (syscall_ring_start + 1) %
        OBSERVABILITY_SYSCALL_RING_CAPACITY;
    --syscall_ring_count;
  }
  insert_index = (syscall_ring_start + syscall_ring_count) %
      OBSERVABILITY_SYSCALL_RING_CAPACITY;
  syscall_ring[insert_index] = observation;
  ++syscall_ring_count;
  last_syscall_tick = observation.tick;
  spinlock_release(&syscall_observation_lock);
}

void boot_observability_emit_stage(const char *stage)
{
  klog_event("{\"type\":\"boot\",\"stage\":\"%s\"}", stage);
}

void boot_observability_poll_system(void)
{
  u64 ticks = interrupt_timer_ticks(0);
  u64 total_pages;
  u64 free_pages;
  u64 used_pages;
  u32 cpu_count = 0;
  u32 process_count;
  u32 hart_id;

  if (ticks - last_system_event_tick <
      OBSERVABILITY_SYSTEM_TICK_INTERVAL) {
    return;
  }

  for (hart_id = 0;
       hart_id < MINIRV_BOOT_MAX_HARTS;
       ++hart_id) {
    if (boot_hart_online[hart_id] != 0) {
      ++cpu_count;
    }
  }

  total_pages = memory_total_pages();
  free_pages = memory_free_pages();
  used_pages = total_pages - free_pages;
  process_count = process_table_capacity() -
      process_count_state(PROCESS_UNUSED);
  last_system_event_tick = ticks;

  klog_event(
      "{\"type\":\"system\",\"cpus\":%u,"
      "\"ticks\":%llu,\"processes\":%u,"
      "\"total_pages\":%llu,\"free_pages\":%llu,"
      "\"used_pages\":%llu}",
      cpu_count,
      (unsigned long long)ticks,
      process_count,
      (unsigned long long)total_pages,
      (unsigned long long)free_pages,
      (unsigned long long)used_pages);
  emit_process_snapshot(ticks);
  emit_pending_syscalls(ticks);
}
