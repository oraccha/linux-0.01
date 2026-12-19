/*
 * syscalls.c - the system call table for wasm
 *
 * kernel/sys.h declares every sys_*() as "int f()" and calls them all
 * with three arguments. A wasm indirect call must match the callee's
 * real type exactly, so each entry here is a wrapper of one fixed type
 * that calls the function with as many arguments as it takes. (No
 * kernel header is included: the prototypes below give each function
 * its arity, and on wasm32 every argument type is an i32.)
 */
typedef long (*sys_fn)(long, long, long);

#define SYS0(name) extern int sys_##name(void); \
static long w_##name(long a, long b, long c) { return sys_##name(); }
#define SYS1(name) extern int sys_##name(long); \
static long w_##name(long a, long b, long c) { return sys_##name(a); }
#define SYS2(name) extern int sys_##name(long, long); \
static long w_##name(long a, long b, long c) { return sys_##name(a, b); }
#define SYS3(name) extern int sys_##name(long, long, long); \
static long w_##name(long a, long b, long c) { return sys_##name(a, b, c); }

/* fork and execve need the user registers: see arch.c */
extern long wasm_sys_fork(void);
extern long wasm_sys_execve(long, long, long);
static long w_fork(long a, long b, long c) { return wasm_sys_fork(); }
static long w_execve(long a, long b, long c) { return wasm_sys_execve(a, b, c); }

SYS0(setup) SYS1(exit) SYS3(read) SYS3(write) SYS3(open) SYS1(close)
SYS3(waitpid) SYS2(creat) SYS2(link) SYS1(unlink) SYS1(chdir) SYS1(time)
SYS0(mknod) SYS2(chmod) SYS3(chown) SYS0(break) SYS2(stat) SYS3(lseek)
SYS0(getpid) SYS0(mount) SYS0(umount) SYS1(setuid) SYS0(getuid)
SYS1(stime) SYS0(ptrace) SYS1(alarm) SYS2(fstat) SYS0(pause) SYS2(utime)
SYS0(stty) SYS0(gtty) SYS2(access) SYS1(nice) SYS0(ftime) SYS0(sync)
SYS2(kill) SYS0(rename) SYS2(mkdir) SYS1(rmdir) SYS1(dup) SYS1(pipe)
SYS1(times) SYS0(prof) SYS1(brk) SYS1(setgid) SYS0(getgid) SYS3(signal)
SYS0(geteuid) SYS0(getegid) SYS0(acct) SYS0(phys) SYS0(lock) SYS3(ioctl)
SYS3(fcntl) SYS0(mpx) SYS2(setpgid) SYS0(ulimit) SYS1(uname) SYS1(umask)
SYS1(chroot) SYS2(ustat) SYS2(dup2) SYS0(getppid) SYS0(getpgrp)
SYS0(setsid)

/* in the order of kernel/sys.h */
sys_fn wasm_sys_call_table[] = { w_setup, w_exit, w_fork, w_read,
w_write, w_open, w_close, w_waitpid, w_creat, w_link,
w_unlink, w_execve, w_chdir, w_time, w_mknod, w_chmod,
w_chown, w_break, w_stat, w_lseek, w_getpid, w_mount,
w_umount, w_setuid, w_getuid, w_stime, w_ptrace, w_alarm,
w_fstat, w_pause, w_utime, w_stty, w_gtty, w_access,
w_nice, w_ftime, w_sync, w_kill, w_rename, w_mkdir,
w_rmdir, w_dup, w_pipe, w_times, w_prof, w_brk, w_setgid,
w_getgid, w_signal, w_geteuid, w_getegid, w_acct, w_phys,
w_lock, w_ioctl, w_fcntl, w_mpx, w_setpgid, w_ulimit,
w_uname, w_umask, w_chroot, w_ustat, w_dup2, w_getppid,
w_getpgrp, w_setsid };
