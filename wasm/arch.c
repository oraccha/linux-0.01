/*
 * arch.c - the wasm "architecture" for Linux 0.01
 *
 * This takes the place of boot/head.s, kernel/system_call.s, asm.s,
 * keyboard.s and mm/page.s:
 *
 *  - physical memory is the wasm linear memory; the page directory and
 *    the two page tables that map the first 8MB are at 0, as head.s put
 *    them, and the kernel's data follows (linked with --global-base)
 *  - user programs run on an i386 interpreter (x86.c) that keeps the
 *    user registers in the task's TSS; it returns here on int $0x80, a
 *    fault, or the end of a time slice, which play the part of traps
 *  - every task has its own wasm call stack, kept by the JS host with
 *    JSPI; switch_to() asks the host to suspend this one and resume (or
 *    start) the next. The C stack in linear memory for a task is the top
 *    of its task_struct page, the kernel stack it had on the 386
 *  - interrupts are taken only between user time slices and in the
 *    idle loop of task 0: the timer from the host's clock, the keyboard
 *    from bytes the host queues
 */
#define __LIBRARY__		/* for the __NR_ numbers */
#include <errno.h>
#include <signal.h>
#include <unistd.h>

#include <linux/config.h>
#include <linux/sched.h>
#include <linux/kernel.h>
#include <linux/tty.h>
#include <asm/segment.h>

#include "x86.h"

#define IMPORT(name) __attribute__((import_module("host"), import_name(name)))
#define EXPORT(name) __attribute__((export_name(name)))

/* switch from the old task's stack to the new one (JSPI suspending) */
IMPORT("swtch") void host_swtch(long old, long new, long entry, long sp);
/* wait up to ms milliseconds for input (JSPI suspending) */
IMPORT("wfi") void host_wfi(int ms);
/* let the host's event loop run: input, timers, drawing (JSPI suspending) */
IMPORT("yield") void host_yield(void);
IMPORT("now") double host_now(void);	/* monotonic, in ms */
IMPORT("time") long host_time(void);	/* time of day, unix seconds */
IMPORT("disk_rw") int host_disk_rw(int write, unsigned long sector, char * buf, int n);
IMPORT("getc") int host_getc(void);	/* next queued key byte, or -1 */
IMPORT("halt") void host_halt(void);

extern int do_exit(long code);
extern void do_no_page(unsigned long error_code, unsigned long address);
extern void do_wp_page(unsigned long error_code, unsigned long address);
extern int find_empty_process(void);
extern int copy_process(int nr);
extern int do_execve(unsigned long * eip, long tmp, char * filename,
	char ** argv, char ** envp);
extern void do_tty_interrupt(int tty);
extern void do_timer(long cpl);
extern void main(void);

extern void do_divide_error(long esp, long error_code);
extern void do_int3(long * esp, long error_code,
		long fs,long es,long ds,
		long ebp,long esi,long edi,
		long edx,long ecx,long ebx,long eax);
extern void do_overflow(long esp, long error_code);
extern void do_bounds(long esp, long error_code);
extern void do_invalid_op(long esp, long error_code);
extern void do_device_not_available(long esp, long error_code);
extern void do_general_protection(long esp, long error_code);

typedef long (*sys_fn)(long, long, long);
extern sys_fn wasm_sys_call_table[];
#define NR_SYSTEM_CALLS 67

#define SLICE 20000	/* user instructions between interrupt checks */

desc_table idt, gdt;

/* bit 0: the host has queued keyboard input */
volatile unsigned long wasm_pending;

EXPORT("pending_addr") unsigned long pending_addr(void)
{
	return (unsigned long) &wasm_pending;
}

void wasm_halt(void)
{
	host_halt();
}

long wasm_unix_time(void)
{
	return host_time();
}

int wasm_disk_rw(int write, unsigned long sector, char * buf, int n)
{
	return host_disk_rw(write, sector, buf, n);
}

int wasm_task_nr(void)
{
	int i;

	for (i = 0; i < NR_TASKS; i++)
		if (task[i] == current)
			return i;
	return -1;
}

/* ---- user space access (what %fs did) ---- */

/* physical address of a user address; faults the page in if need be */
static unsigned long user_phys(unsigned long addr, int write)
{
	unsigned long lin = get_base(current->ldt[2]) + addr;
	unsigned long pde, pte;

	for (;;) {
		pde = pg_dir[lin >> 22];
		if (pde & 1) {
			pte = ((unsigned long *) (pde & 0xfffff000))[(lin >> 12) & 0x3ff];
			if (pte & 1)
				return (pte & 0xfffff000) | (lin & 0xfff);
		}
		/* as a kernel-mode page fault: the 386 ignores write
		 * protection at CPL 0, hence verify_area() */
		do_no_page(write ? 2 : 0, lin);
	}
}

unsigned long wasm_get_fs(unsigned long addr, int size)
{
	unsigned long v = 0;
	int i;

	if (current->kfs) {
		__builtin_memcpy(&v, (void *) addr, size);
		return v;
	}
	for (i = 0; i < size; i++)
		v |= (unsigned long) *(unsigned char *) user_phys(addr + i, 0) << (8 * i);
	return v;
}

void wasm_put_fs(unsigned long addr, int size, unsigned long val)
{
	int i;

	if (current->kfs) {
		__builtin_memcpy((void *) addr, &val, size);
		return;
	}
	for (i = 0; i < size; i++)
		*(unsigned char *) user_phys(addr + i, 1) = val >> (8 * i);
}

/* exec.c's cp_block: always to user space (it loads es with 0x17) */
void wasm_copy_to_user(unsigned long to, const char * from, int n)
{
	while (n > 0) {
		int chunk = 4096 - (to & 0xfff);

		if (chunk > n)
			chunk = n;
		__builtin_memcpy((void *) user_phys(to, 1), from, chunk);
		to += chunk;
		from += chunk;
		n -= chunk;
	}
}

/* ---- task switching ---- */

void wasm_switch_to(struct task_struct * next)
{
	struct task_struct * prev = current;
	long entry;

	if (next == prev)
		return;
	current = next;
	entry = next->wasm_entry;
	next->wasm_entry = 0;
	host_swtch((long) prev, (long) next, entry, (long) next + PAGE_SIZE);
}

/* the host calls this on a fresh stack to start a new task */
EXPORT("thread_start") void thread_start(long entry)
{
	((void (*)(void)) entry)();
	panic("a task's first function returned");
}

/* ---- interrupts ---- */

static double next_tick, next_yield;

#define YIELD_MS 16	/* a busy machine gives the page a turn this often */

/* keyboard.s: bytes into the console read queue, then cook them */
static void keyboard_interrupt(void)
{
	struct tty_queue * q = &tty_table[0].read_q;
	int c;

	while ((c = host_getc()) >= 0)
		if (LEFT(*q))
			PUTCH(c, *q);
	if (q->proc_list)
		q->proc_list->state = TASK_RUNNING;
	do_tty_interrupt(0);
}

/* timer_interrupt: the ticks that have passed since the last check */
static void timer_interrupt(int cpl)
{
	double now = host_now();
	int n, i;

	if (now >= next_yield) {
		/* the JS host only gets control when we wait or yield */
		next_yield = now + YIELD_MS;
		host_yield();
	}
	if (now < next_tick)
		return;
	n = (int) ((now - next_tick) / (1000 / HZ)) + 1;
	next_tick += n * (1000.0 / HZ);
	jiffies += n;
	for (i = 0; i < n && i < 10; i++)
		do_timer(cpl);
}

static void poll_interrupts(int cpl)
{
	if (wasm_pending & 1) {
		wasm_pending &= ~1;
		keyboard_interrupt();
	}
	timer_interrupt(cpl);
}

/*
 * Task 0's idle loop calls this after schedule() found nothing else
 * to run: wait for input or for the next alarm to come due.
 */
void wasm_idle(void)
{
	int i, ms = 1000;

	poll_interrupts(0);
	for (i = 1; i < NR_TASKS; i++)
		if (task[i] && task[i]->state == TASK_RUNNING)
			return;
	for (i = 1; i < NR_TASKS; i++)
		if (task[i] && task[i]->alarm) {
			int t = (task[i]->alarm - jiffies + 1) * (1000 / HZ);

			if (t < ms)
				ms = t;
		}
	if (ms < 1000 / HZ)
		ms = 1000 / HZ;
	host_wfi(ms);
	poll_interrupts(0);
}

/* ---- back to user mode ---- */

/* ret_from_sys_call in system_call.s: deliver one pending signal */
static void do_signal(void)
{
	struct task_struct * t = current;
	struct tss_struct * r = &t->tss;
	unsigned long sig, handler, sp;

	if (t == task[0])
		return;
	while (t->signal) {
		sig = __builtin_ctz(t->signal);
		t->signal &= ~(1UL << sig);
		handler = (unsigned long) t->sig_fn[sig];
		if (handler == 1)		/* ignore */
			continue;
		if (handler == 0) {		/* default: exit */
			if (sig + 1 == SIGCHLD)
				continue;
			do_exit(sig + 1);
		}
		t->sig_fn[sig] = NULL;
		sp = r->esp - 28;
		r->esp = sp;
		verify_area((void *) sp, 28);
		put_fs_long((unsigned long) t->sig_restorer, (unsigned long *) sp);
		put_fs_long(sig + 1, (unsigned long *) (sp + 4));
		put_fs_long(r->eax, (unsigned long *) (sp + 8));
		put_fs_long(r->ecx, (unsigned long *) (sp + 12));
		put_fs_long(r->edx, (unsigned long *) (sp + 16));
		put_fs_long(r->eflags, (unsigned long *) (sp + 20));
		put_fs_long(r->eip, (unsigned long *) (sp + 24));
		r->eip = handler;
		return;
	}
}

/* _system_call: the call number in eax, arguments in ebx ecx edx */
static void system_call(void)
{
	struct tss_struct * r = &current->tss;
	unsigned long nr = r->eax;

	if (nr > NR_SYSTEM_CALLS - 1) {
		r->eax = -1;
		return;
	}
	r->eax = wasm_sys_call_table[nr](r->ebx, r->ecx, r->edx);
	if (current->state || !current->counter)
		schedule();
	do_signal();
}

/* the CPU's view of a trap: eip cs eflags esp ss, as asm.s passed it */
static void user_trap(int trap, struct x86_cpu * cpu)
{
	struct tss_struct * r = &current->tss;
	long frame[5] = { cpu->trap_eip, 0x0f, r->eflags, r->esp, 0x17 };

	if (trap == X86_INT3 || trap == X86_OVERFLOW)
		frame[0] = r->eip;
	switch (trap) {
	case X86_INT3:
		do_int3(frame, 0, 0x17, 0x17, 0x17, r->ebp, r->esi, r->edi,
			r->edx, r->ecx, r->ebx, r->eax);
		return;
	case X86_DE: do_divide_error((long) frame, 0); break;
	case X86_OVERFLOW: do_overflow((long) frame, 0); break;
	case X86_BR: do_bounds((long) frame, 0); break;
	case X86_UD: do_invalid_op((long) frame, 0); break;
	case X86_NM: do_device_not_available((long) frame, 0); break;
	default: do_general_protection((long) frame, 0); break;
	}
}

static void user_loop(void) __attribute__((noreturn));
static void user_loop(void)
{
	struct x86_cpu cpu;
	struct tss_struct * r = &current->tss;
	int trap;

	for (;;) {
		cpu.regs = (u32 *) &r->eax;
		cpu.eip = r->eip;
		cpu.eflags = r->eflags;
		cpu.base = get_base(current->ldt[2]);
		cpu.limit = get_limit(0x17);
		cpu.mem_end = HIGH_MEMORY;
		trap = x86_run(&cpu, SLICE);
		r->eip = cpu.eip;
		r->eflags = cpu.eflags;
		switch (trap) {
		case X86_SYSCALL:
			system_call();
			break;
		case X86_PF:		/* page.s */
			if (cpu.fault_err & 1)
				do_wp_page(cpu.fault_err, cpu.fault_addr);
			else
				do_no_page(cpu.fault_err, cpu.fault_addr);
			break;
		case X86_BUDGET:	/* as if a timer tick came in user mode */
			poll_interrupts(3);
			do_signal();
			break;
		default:
			user_trap(trap, &cpu);
			break;
		}
	}
}

/* a fork()ed child starts here, returning 0 from the system call */
void wasm_ret_from_fork(void)
{
	do_signal();
	user_loop();
}

/* ---- system calls that need the register frame ---- */

long wasm_sys_fork(void)
{
	int nr = find_empty_process();

	if (nr < 0)
		return nr;
	return copy_process(nr);
}

long wasm_sys_execve(long filename, long argv, long envp)
{
	struct tss_struct * r = &current->tss;
	/* eip cs eflags esp ss: do_execve sets [0] and [3] */
	unsigned long frame[5] = { r->eip, 0x0f, r->eflags, r->esp, 0x17 };
	int ret;

	ret = do_execve(frame, 0, (char *) filename, (char **) argv,
		(char **) envp);
	if (!ret) {
		r->eip = frame[0];
		r->esp = frame[3];
	}
	return ret;
}

/* ---- kernel threads (task 0 and init) ---- */

/* start a task running fn, sharing what fork() would share */
int kernel_thread(void (*fn)(void))
{
	int nr = find_empty_process(), pid;

	if (nr < 0)
		return nr;
	pid = copy_process(nr);
	if (pid >= 0)
		task[nr]->wasm_entry = (long) fn;
	return pid;
}

long wasm_ksyscall(long nr, long a, long b, long c)
{
	long ret;

	if (nr == __NR_fork)
		panic("fork() in a kernel thread: use kernel_thread()");
	if (nr < 0 || nr > NR_SYSTEM_CALLS - 1)
		return -ENOSYS;
	if (nr == __NR_execve) {
		/* on success this thread becomes the user program */
		current->tss.eflags = 0x202;
		ret = wasm_sys_execve(a, b, c);
		if (ret)
			return ret;
		current->tss.eax = 0;
		do_signal();
		user_loop();
	}
	ret = wasm_sys_call_table[nr](a, b, c);
	if (current->state || !current->counter)
		schedule();
	return ret;
}

/* ---- boot ---- */

/* setup_paging in head.s: identity-map the first 8MB */
static void setup_paging(void)
{
	unsigned long * pg0 = (unsigned long *) 0x1000;
	int i;

	__builtin_memset((void *) 0, 0, 0x4000);
	pg_dir[0] = 0x1000 + 7;
	pg_dir[1] = 0x2000 + 7;
	for (i = 0; i < 2048; i++)
		pg0[i] = (i << 12) + 7;
}

EXPORT("kernel_boot") void kernel_boot(void)
{
	setup_paging();
	next_tick = host_now();
	main();
}
