#ifndef MINIRV_CORE_TRAP_FRAME_H
#define MINIRV_CORE_TRAP_FRAME_H

#define MINIRV_TRAP_FRAME_KERNEL_SATP 0
#define MINIRV_TRAP_FRAME_KERNEL_SP 8
#define MINIRV_TRAP_FRAME_KERNEL_TRAP 16
#define MINIRV_TRAP_FRAME_KERNEL_HART_ID 24
#define MINIRV_TRAP_FRAME_USER_SATP 32
#define MINIRV_TRAP_FRAME_USER_EPC 40
#define MINIRV_TRAP_FRAME_RA 48
#define MINIRV_TRAP_FRAME_SP 56
#define MINIRV_TRAP_FRAME_GP 64
#define MINIRV_TRAP_FRAME_TP 72
#define MINIRV_TRAP_FRAME_T0 80
#define MINIRV_TRAP_FRAME_T1 88
#define MINIRV_TRAP_FRAME_T2 96
#define MINIRV_TRAP_FRAME_S0 104
#define MINIRV_TRAP_FRAME_S1 112
#define MINIRV_TRAP_FRAME_A0 120
#define MINIRV_TRAP_FRAME_A1 128
#define MINIRV_TRAP_FRAME_A2 136
#define MINIRV_TRAP_FRAME_A3 144
#define MINIRV_TRAP_FRAME_A4 152
#define MINIRV_TRAP_FRAME_A5 160
#define MINIRV_TRAP_FRAME_A6 168
#define MINIRV_TRAP_FRAME_A7 176
#define MINIRV_TRAP_FRAME_S2 184
#define MINIRV_TRAP_FRAME_S3 192
#define MINIRV_TRAP_FRAME_S4 200
#define MINIRV_TRAP_FRAME_S5 208
#define MINIRV_TRAP_FRAME_S6 216
#define MINIRV_TRAP_FRAME_S7 224
#define MINIRV_TRAP_FRAME_S8 232
#define MINIRV_TRAP_FRAME_S9 240
#define MINIRV_TRAP_FRAME_S10 248
#define MINIRV_TRAP_FRAME_S11 256
#define MINIRV_TRAP_FRAME_T3 264
#define MINIRV_TRAP_FRAME_T4 272
#define MINIRV_TRAP_FRAME_T5 280
#define MINIRV_TRAP_FRAME_T6 288
#define MINIRV_TRAP_FRAME_KERNEL_GP 296
#define MINIRV_TRAP_FRAME_MAGIC 304

#ifndef __ASSEMBLER__

#include "../../include/base/types.h"
#include "../../include/base/constants.h"
#include "../syscall/syscall_internal.h"

#define MINIRV_TRAP_FRAME_MAGIC_VALUE 0x4d52565452415031ULL

struct user_trap_frame {
  u64 kernel_satp;
  u64 kernel_stack_pointer;
  vaddr_t kernel_trap_handler;
  u64 kernel_hart_id;
  u64 user_satp;
  vaddr_t user_program_counter;
  u64 ra;
  u64 sp;
  u64 gp;
  u64 tp;
  u64 t0;
  u64 t1;
  u64 t2;
  u64 s0;
  u64 s1;
  u64 a0;
  u64 a1;
  u64 a2;
  u64 a3;
  u64 a4;
  u64 a5;
  u64 a6;
  u64 a7;
  u64 s2;
  u64 s3;
  u64 s4;
  u64 s5;
  u64 s6;
  u64 s7;
  u64 s8;
  u64 s9;
  u64 s10;
  u64 s11;
  u64 t3;
  u64 t4;
  u64 t5;
  u64 t6;
  u64 kernel_global_pointer;
  u64 magic;
  struct syscall_context syscall;
};

#define MINIRV_TRAP_FRAME_OFFSET(field) \
  __builtin_offsetof(struct user_trap_frame, field)

_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(kernel_satp) ==
        MINIRV_TRAP_FRAME_KERNEL_SATP,
    "kernel_satp offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(kernel_stack_pointer) ==
        MINIRV_TRAP_FRAME_KERNEL_SP,
    "kernel stack pointer offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(kernel_trap_handler) ==
        MINIRV_TRAP_FRAME_KERNEL_TRAP,
    "kernel Trap handler offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(kernel_hart_id) ==
        MINIRV_TRAP_FRAME_KERNEL_HART_ID,
    "kernel hart offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(user_satp) ==
        MINIRV_TRAP_FRAME_USER_SATP,
    "user satp offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(user_program_counter) ==
        MINIRV_TRAP_FRAME_USER_EPC,
    "user EPC offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(ra) == MINIRV_TRAP_FRAME_RA,
    "ra offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(a0) == MINIRV_TRAP_FRAME_A0,
    "a0 offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(t6) == MINIRV_TRAP_FRAME_T6,
    "t6 offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(kernel_global_pointer) ==
        MINIRV_TRAP_FRAME_KERNEL_GP,
    "kernel global pointer offset mismatch");
_Static_assert(
    MINIRV_TRAP_FRAME_OFFSET(magic) ==
        MINIRV_TRAP_FRAME_MAGIC,
    "magic offset mismatch");
_Static_assert(sizeof(struct user_trap_frame) <=
                   MINIRV_PAGE_SIZE,
               "user Trap frame must fit in one page");

#endif

#endif
