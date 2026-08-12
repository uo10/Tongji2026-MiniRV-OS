#ifndef MINIRV_FORK_PROCESS_IO_DOUBLE_H
#define MINIRV_FORK_PROCESS_IO_DOUBLE_H

#include "../../../include/api/io/process_io.h"
#include "../../../include/base/types.h"

void fork_test_io_reset(void);
void fork_test_io_fail_next_create(void);
void fork_test_io_fail_next_clone(void);

struct process_io *fork_test_io_create_source(void);

u64 fork_test_io_create_count(void);
u64 fork_test_io_clone_count(void);
u64 fork_test_io_destroy_count(void);
u64 fork_test_io_live_count(void);
u64 fork_test_io_error_count(void);

#endif
