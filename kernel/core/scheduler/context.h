#ifndef MINIRV_CORE_SCHEDULER_CONTEXT_H
#define MINIRV_CORE_SCHEDULER_CONTEXT_H

#include "../../include/base/types.h"

typedef void (*scheduler_process_entry_t)(void *argument);

struct scheduler_context {
  u64 return_address;
  u64 stack_pointer;
  u64 saved_register_0;
  u64 saved_register_1;
  u64 saved_register_2;
  u64 saved_register_3;
  u64 saved_register_4;
  u64 saved_register_5;
  u64 saved_register_6;
  u64 saved_register_7;
  u64 saved_register_8;
  u64 saved_register_9;
  u64 saved_register_10;
  u64 saved_register_11;
};

void scheduler_context_switch(
    struct scheduler_context *previous,
    const struct scheduler_context *next);

#endif
