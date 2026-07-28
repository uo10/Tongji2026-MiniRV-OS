#ifndef MINIRV_CORE_ARCH_RISCV_CSR_H
#define MINIRV_CORE_ARCH_RISCV_CSR_H

#include "../../../include/base/types.h"

#define RISCV_SSTATUS_SIE (1ULL << 1)

static inline u64 riscv_read_sstatus(void)
{
  u64 value;
  __asm__ volatile("csrr %0, sstatus" : "=r"(value));
  return value;
}

static inline u64 riscv_read_hart_id(void)
{
  u64 value;
  __asm__ volatile("mv %0, tp" : "=r"(value));
  return value;
}

static inline u64 riscv_interrupt_disable(void)
{
  u64 previous;

  __asm__ volatile(
      "csrrc %0, sstatus, %1"
      : "=r"(previous)
      : "r"(RISCV_SSTATUS_SIE)
      : "memory");

  return previous;
}

static inline void riscv_interrupt_enable(void)
{
  __asm__ volatile(
      "csrs sstatus, %0"
      :
      : "r"(RISCV_SSTATUS_SIE)
      : "memory");
}

static inline u64 riscv_read_sie(void)
{
  u64 value;
  __asm__ volatile("csrr %0, sie" : "=r"(value));
  return value;
}

static inline u64 riscv_read_satp(void)
{
  u64 value;
  __asm__ volatile("csrr %0, satp" : "=r"(value));
  return value;
}

static inline void riscv_write_satp(u64 value)
{
  __asm__ volatile("csrw satp, %0" : : "r"(value) : "memory");
}

static inline void riscv_flush_tlb_all(void)
{
  __asm__ volatile("sfence.vma zero, zero" ::: "memory");
}

static inline void riscv_memory_fence(void)
{
  __asm__ volatile("fence rw, rw" ::: "memory");
}

static inline void riscv_wait_for_interrupt(void)
{
  __asm__ volatile("wfi");
}

#endif
