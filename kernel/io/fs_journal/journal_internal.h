#ifndef MINIRV_FS_JOURNAL_INTERNAL_H
#define MINIRV_FS_JOURNAL_INTERNAL_H

#include "../buffer_cache/buffer_cache_internal.h"
#include "../filesystem/fs_format.h"

/* B 文件系统内部的固定块级 redo journal。 */
i32 journal_system_init(const struct minirv_superblock *superblock);
i32 journal_begin(void);
i32 journal_mark_dirty(struct minirv_buffer *buffer);
i32 journal_commit(void);
i32 journal_abort(void);

#endif
