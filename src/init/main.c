#define __LIBRARY__
#include <unistd.h>
#include <time.h>

/*
 * we need this inline - forking from kernel space will result
 * in NO COPY ON WRITE (!!!), until an execve is executed. This
 * is no problem, but for the stack. This is handled by not letting
 * main() use the stack at all after fork(). Thus, no function
 * calls - which means inline code for fork too, as otherwise we
 * would use the stack upon exit from 'fork()'.
 *
 * Actually only pause and fork are needed inline, so that there
 * won't be any messing with the stack from main(), but we define
 * some others too.
 */
/*
 * Modern gcc: these can't be 'static' after the prototypes in unistd.h,
 * so use gnu89 'extern inline' (inline-only, no out-of-line copy) and
 * force inlining to keep the "no stack after fork()" property.
 */
#define SC_INLINE extern inline __attribute__((always_inline))
SC_INLINE _syscall0(int,fork)
SC_INLINE _syscall0(int,pause)
SC_INLINE _syscall0(int,setup)
SC_INLINE _syscall0(int,sync)

#include <linux/tty.h>
#include <linux/sched.h>
#include <linux/head.h>
#include <asm/system.h>
#include <asm/io.h>

#include <stddef.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>

#include <linux/fs.h>

static char printbuf[1024];

extern int vsprintf();
extern void init(void);
extern void hd_init(void);
extern long kernel_mktime(struct tm * tm);
extern long startup_time;

/*
 * Yeah, yeah, it's ugly, but I cannot find how to do this correctly
 * and this seems to work. I anybody has more info on the real-time
 * clock I'd be interested. Most of this was trial and error, and some
 * bios-listing reading. Urghh.
 */

#define CMOS_READ(addr) ({ \
outb_p(0x80|addr,0x70); \
inb_p(0x71); \
})

#define BCD_TO_BIN(val) ((val)=((val)&15) + ((val)>>4)*10)

#ifdef __wasm__
extern long wasm_unix_time(void);
extern int kernel_thread(void (*fn)(void));
extern void wasm_idle(void);
extern int sys_pause(void);

/* wasm: no CMOS clock; the host gives the time of day */
static void time_init(void)
{
	startup_time = wasm_unix_time();
}
#else
static void time_init(void)
{
	struct tm time;

	do {
		time.tm_sec = CMOS_READ(0);
		time.tm_min = CMOS_READ(2);
		time.tm_hour = CMOS_READ(4);
		time.tm_mday = CMOS_READ(7);
		time.tm_mon = CMOS_READ(8)-1;
		time.tm_year = CMOS_READ(9);
	} while (time.tm_sec != CMOS_READ(0));
	BCD_TO_BIN(time.tm_sec);
	BCD_TO_BIN(time.tm_min);
	BCD_TO_BIN(time.tm_hour);
	BCD_TO_BIN(time.tm_mday);
	BCD_TO_BIN(time.tm_mon);
	BCD_TO_BIN(time.tm_year);
	startup_time = kernel_mktime(&time);
}
#endif

void main(void)		/* This really IS void, no error here. */
{			/* The startup routine assumes (well, ...) this */
/*
 * Interrupts are still disabled. Do necessary setups, then
 * enable them
 */
	time_init();
	tty_init();
	trap_init();
	sched_init();
	buffer_init();
	hd_init();
	sti();
#ifdef __wasm__
/*
 * wasm: main() cannot drop to user mode and fork, as there is no way to
 * copy a wasm call stack. init() starts as a kernel thread of its own
 * instead, and task 0 is the idle loop: pause() schedules, and when
 * nothing else can run, wasm_idle() waits for the next interrupt.
 */
	current->kfs = 1;
	kernel_thread(init);
	for(;;) {
		sys_pause();
		wasm_idle();
	}
#else
	move_to_user_mode();
	if (!fork()) {		/* we count on this going ok */
		init();
	}
#endif
/*
 *   NOTE!!   For any other task 'pause()' would mean we have to get a
 * signal to awaken, but task0 is the sole exception (see 'schedule()')
 * as task 0 gets activated at every idle moment (when no other tasks
 * can run). For task0 'pause()' just means we go check if some other
 * task can run, and if not we return here.
 */
	for(;;) pause();
}

static int printf(const char *fmt, ...)
{
	va_list args;
	int i;

	va_start(args, fmt);
	write(1,printbuf,i=vsprintf(printbuf, fmt, args));
	va_end(args);
	return i;
}

static char * argv[] = { "-",NULL };
static char * envp[] = { "HOME=/usr/root", NULL };

#ifdef __wasm__
/*
 * wasm: what the two fork() children of init() do, as kernel threads
 * (see main()). The code is the same; it just starts in a function.
 */
static void start_update(void)
{
	_exit(execve("/bin/update",NULL,NULL));
}

static void start_shell(void)
{
	close(0);close(1);close(2);
	setsid();
	(void) open("/dev/tty0",O_RDWR,0);
	(void) dup(0);
	(void) dup(0);
	_exit(execve("/bin/sh",argv,envp));
}
#endif

void init(void)
{
	int i,j;

	setup();
#ifdef __wasm__
	kernel_thread(start_update);
#else
	if (!fork())
		_exit(execve("/bin/update",NULL,NULL));
#endif
	(void) open("/dev/tty0",O_RDWR,0);
	(void) dup(0);
	(void) dup(0);
	printf("%d buffers = %d bytes buffer space\n\r",NR_BUFFERS,
		NR_BUFFERS*BLOCK_SIZE);
	printf(" Ok.\n\r");
#ifdef __wasm__
	if ((i=kernel_thread(start_shell))<0)
		printf("Fork failed in init\r\n");
#else
	if ((i=fork())<0)
		printf("Fork failed in init\r\n");
	else if (!i) {
		close(0);close(1);close(2);
		setsid();
		(void) open("/dev/tty0",O_RDWR,0);
		(void) dup(0);
		(void) dup(0);
		_exit(execve("/bin/sh",argv,envp));
	}
#endif
	j=wait(&i);
	printf("child %d died with code %04x\n",j,i);
	sync();
	_exit(0);	/* NOTE! _exit, not exit() */
}
