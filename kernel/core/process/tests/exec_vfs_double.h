#ifndef MINIRV_CORE_PROCESS_TESTS_EXEC_VFS_DOUBLE_H
#define MINIRV_CORE_PROCESS_TESTS_EXEC_VFS_DOUBLE_H

#include "../../../include/base/types.h"

void exec_test_vfs_reset(void);
void exec_test_vfs_fail_next_read(void);
u64 exec_test_vfs_open_count(void);
u64 exec_test_vfs_close_count(void);
u64 exec_test_vfs_live_count(void);
u64 exec_test_vfs_error_count(void);

#endif
