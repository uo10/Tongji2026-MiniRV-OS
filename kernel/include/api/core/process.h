#ifndef MINIRV_CORE_PROCESS_H
#define MINIRV_CORE_PROCESS_H

#include "../../base/types.h"

struct address_space;
struct process;
struct process_io;
struct spinlock;

void process_system_init(void);
void process_create_first_user(void);

struct process *process_current(void);
struct address_space *process_current_address_space(void);
struct process_io *process_current_io(void);

process_id_t process_current_id(void);

void process_sleep(void *channel, struct spinlock *lock);
void process_wakeup(void *channel);

i32 process_fork(void);
void process_exit(i32 status);
i32 process_wait(vaddr_t user_status_address);

#endif

