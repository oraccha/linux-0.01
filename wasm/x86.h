/*
 * x86.h - a small i386 user-mode interpreter (wasm/x86.c)
 *
 * It runs the user programs of Linux 0.01 (32-bit, flat inside one LDT
 * segment) and returns to the kernel on a system call, a fault or the
 * end of a time slice, the way a CPU traps into the kernel.
 */
#ifndef _X86_H
#define _X86_H

typedef unsigned int u32;
typedef int s32;
typedef unsigned short u16;
typedef short s16;
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned long long u64;
typedef long long s64;

/* why x86_run() returned */
#define X86_BUDGET	0	/* time slice used up */
#define X86_SYSCALL	1	/* int $0x80, eip is past it */
#define X86_INT3	2	/* int3, eip is past it */
#define X86_OVERFLOW	3	/* into or int $4, eip is past it */
#define X86_PF		14	/* page fault, eip is at the instruction */
#define X86_GP		13	/* general protection */
#define X86_UD		6	/* invalid opcode */
#define X86_DE		20	/* divide error (trap 0) */
#define X86_BR		5	/* bound range */
#define X86_NM		7	/* coprocessor instruction (no FPU) */

struct x86_cpu {
	u32 *regs;		/* eax ecx edx ebx esp ebp esi edi */
	u32 eip, eflags;
	u32 base;		/* linear address of the user segment */
	u32 limit;		/* its size in bytes */
	u32 mem_end;		/* physical memory size */
	u32 fault_addr;		/* X86_PF: linear address (cr2) */
	u32 fault_err;		/* X86_PF: error code */
	u32 trap_eip;		/* eip of the instruction that trapped */
};

int x86_run(struct x86_cpu *cpu, int budget);

#endif
