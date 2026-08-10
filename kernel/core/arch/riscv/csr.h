#ifndef MINIRV_CORE_ARCH_RISCV_CSR_H
#define MINIRV_CORE_ARCH_RISCV_CSR_H

#include "../../../include/base/types.h"

#define RISCV_SSTATUS_SIE (1ULL << 1)
#define RISCV_SSTATUS_SPIE (1ULL << 5)
#define RISCV_SSTATUS_SPP (1ULL << 8)
#define RISCV_SIE_SSIE (1ULL << 1)
#define RISCV_SIE_SEIE (1ULL << 9)
#define RISCV_SIP_SSIP (1ULL << 1)
#define RISCV_SCAUSE_INTERRUPT (1ULL << 63)
#define RISCV_SCAUSE_SUPERVISOR_SOFTWARE 1ULL
#define RISCV_SCAUSE_SUPERVISOR_EXTERNAL 9ULL
#define RISCV_SCAUSE_ILLEGAL_INSTRUCTION 2ULL
#define RISCV_SCAUSE_USER_ECALL 8ULL

static inline u64 riscv_read_sstatus(void)
{
  u64 value;
  __asm__ volatile("csrr %0, sstatus" : "=r"(value));
  return value;
}

static inline void riscv_write_sstatus(u64 value)
{
  __asm__ volatile("csrw sstatus, %0" : : "r"(value) : "memory");
}

static inline u64 riscv_read_hart_id(void)
{
  u64 value;
  __asm__ volatile("mv %0, tp" : "=r"(value));
  return value;
}

static inline u64 riscv_read_global_pointer(void)
{
  u64 value;
  __asm__ volatile("mv %0, gp" : "=r"(value));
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

static inline void riscv_set_sie(u64 mask)
{
  __asm__ volatile("csrs sie, %0" : : "r"(mask) : "memory");
}

static inline void riscv_clear_sie(u64 mask)
{
  __asm__ volatile("csrc sie, %0" : : "r"(mask) : "memory");
}

static inline u64 riscv_read_sip(void)
{
  u64 value;
  __asm__ volatile("csrr %0, sip" : "=r"(value));
  return value;
}

static inline void riscv_clear_sip(u64 mask)
{
  __asm__ volatile("csrc sip, %0" : : "r"(mask) : "memory");
}

static inline u64 riscv_read_scause(void)
{
  u64 value;
  __asm__ volatile("csrr %0, scause" : "=r"(value));
  return value;
}

static inline vaddr_t riscv_read_sepc(void)
{
  vaddr_t value;
  __asm__ volatile("csrr %0, sepc" : "=r"(value));
  return value;
}

static inline void riscv_write_sepc(vaddr_t value)
{
  __asm__ volatile("csrw sepc, %0" : : "r"(value) : "memory");
}

static inline vaddr_t riscv_read_stval(void)
{
  vaddr_t value;
  __asm__ volatile("csrr %0, stval" : "=r"(value));
  return value;
}

static inline void riscv_write_stvec(vaddr_t address)
{
  __asm__ volatile("csrw stvec, %0" : : "r"(address) : "memory");
}

static inline vaddr_t riscv_read_stvec(void)
{
  vaddr_t value;
  __asm__ volatile("csrr %0, stvec" : "=r"(value));
  return value;
}

static inline u64 riscv_read_sscratch(void)
{
  u64 value;
  __asm__ volatile("csrr %0, sscratch" : "=r"(value));
  return value;
}

static inline void riscv_write_sscratch(u64 value)
{
  __asm__ volatile("csrw sscratch, %0" : : "r"(value) : "memory");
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
