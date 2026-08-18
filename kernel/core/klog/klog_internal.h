#ifndef MINIRV_CORE_KLOG_INTERNAL_H
#define MINIRV_CORE_KLOG_INTERNAL_H

#include <stdarg.h>

#include "../../include/base/types.h"

enum klog_level {
  KLOG_LEVEL_DEBUG = 0,
  KLOG_LEVEL_INFO = 1,
  KLOG_LEVEL_WARN = 2,
  KLOG_LEVEL_ERROR = 3
};

void klog_system_init(enum klog_level minimum_level);
void klog_set_level(enum klog_level minimum_level);
enum klog_level klog_get_level(void);

__attribute__((format(printf, 2, 3)))
void klog_log(enum klog_level level,
              const char *format,
              ...);
void klog_vlog(enum klog_level level,
               const char *format,
               va_list arguments);

/* 生产观测事件使用独立行，不添加普通日志级别前缀。 */
__attribute__((format(printf, 1, 2)))
void klog_event(const char *format, ...);

__attribute__((noreturn, format(printf, 1, 2)))
void panic(const char *format, ...);

#endif
