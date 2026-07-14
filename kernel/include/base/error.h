#ifndef MINIRV_BASE_ERROR_H
#define MINIRV_BASE_ERROR_H

enum minirv_error {
  MINIRV_OK       = 0,
  MINIRV_EINVAL   = -1,
  MINIRV_ENOMEM   = -2,
  MINIRV_ENOENT   = -3,
  MINIRV_EIO      = -4,
  MINIRV_EBUSY    = -5,
  MINIRV_EFAULT   = -6,
  MINIRV_ENOSPC   = -7,
  MINIRV_EEXIST   = -8,
  MINIRV_ENOSYS   = -9,
  MINIRV_EAGAIN   = -10
};

#endif

