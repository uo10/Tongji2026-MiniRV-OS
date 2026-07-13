#ifndef MINIRV_USER_PROCESS_INFO_H
#define MINIRV_USER_PROCESS_INFO_H

#define MINIRV_USER_PROCESS_NAME_LENGTH 32

enum minirv_user_process_state {
  MINIRV_USER_PROCESS_UNUSED = 0,
  MINIRV_USER_PROCESS_SLEEPING = 1,
  MINIRV_USER_PROCESS_RUNNABLE = 2,
  MINIRV_USER_PROCESS_RUNNING = 3,
  MINIRV_USER_PROCESS_ZOMBIE = 4
};

struct minirv_process_info {
  int pid;
  int parent_pid;
  int state;
  unsigned long long memory_pages;
  char name[MINIRV_USER_PROCESS_NAME_LENGTH];
};

#endif

