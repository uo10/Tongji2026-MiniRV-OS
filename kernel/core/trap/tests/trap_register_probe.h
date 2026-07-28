#ifndef MINIRV_TRAP_REGISTER_PROBE_H
#define MINIRV_TRAP_REGISTER_PROBE_H

#include "../../../include/base/types.h"

#define MINIRV_TRAP_PROBE_REGISTER_COUNT 15U

void trap_register_probe(u64 *captured_registers);

#endif
