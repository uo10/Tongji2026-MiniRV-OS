#include "first_user_storage_double.h"
#include "../../../include/api/io/storage.h"
#include "../../../include/base/error.h"

static volatile u64 first_user_storage_late_calls;
static volatile u32 first_user_storage_fail_late;

void first_user_test_storage_reset(void)
{
  first_user_storage_late_calls = 0;
  first_user_storage_fail_late = 0;
}

void first_user_test_storage_fail_next_late(void)
{
  first_user_storage_fail_late = 1;
}

i32 filesystem_init_late(void)
{
  ++first_user_storage_late_calls;
  if (first_user_storage_fail_late != 0) {
    first_user_storage_fail_late = 0;
    return MINIRV_EIO;
  }

  return MINIRV_OK;
}

u64 first_user_test_storage_late_count(void)
{
  return first_user_storage_late_calls;
}
