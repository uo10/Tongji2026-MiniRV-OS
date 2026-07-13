#ifndef MINIRV_IO_STORAGE_H
#define MINIRV_IO_STORAGE_H

#include "../../base/types.h"

i32 block_device_system_init(void);
i32 buffer_cache_system_init(void);

i32 filesystem_init_early(void);
i32 filesystem_init_late(void);

#endif

