#ifndef MINIRV_USER_SYSTEM_INFO_H
#define MINIRV_USER_SYSTEM_INFO_H

struct minirv_system_info {
  unsigned long long total_pages;
  unsigned long long free_pages;
  unsigned long long process_count;
  unsigned long long uptime_ticks;
};

#endif

