/* Tiny libc: raw Linux 0.01 system calls + a few string helpers. */
#include "lib.h"

int errno;

static int sc(int nr, int a, int b, int c)
{
	int r;
	__asm__ volatile ("int $0x80" : "=a" (r) : "0" (nr), "b" (a), "c" (b), "d" (c) : "memory");
	if (r < 0) { errno = -r; return -1; }
	return r;
}

int exit(int s)                        { for (;;) sc(1, s, 0, 0); }
int fork(void)                         { return sc(2, 0, 0, 0); }
int read(int fd, void *b, int n)       { return sc(3, fd, (int)b, n); }
int write(int fd, const void *b, int n){ return sc(4, fd, (int)b, n); }
int open(const char *p, int f, int m)  { return sc(5, (int)p, f, m); }
int close(int fd)                      { return sc(6, fd, 0, 0); }
int waitpid(int p, int *s, int o)      { return sc(7, p, (int)s, o); }
int unlink(const char *p)              { return sc(10, (int)p, 0, 0); }
int execve(const char *p, char **a, char **e) { return sc(11, (int)p, (int)a, (int)e); }
int chdir(const char *p)               { return sc(12, (int)p, 0, 0); }
int time(long *t)                      { return sc(13, (int)t, 0, 0); }
int stat(const char *p, void *s)       { return sc(18, (int)p, (int)s, 0); }
int getpid(void)                       { return sc(20, 0, 0, 0); }
int sync(void)                         { return sc(36, 0, 0, 0); }
int mkdir(const char *p, int m)        { return sc(39, (int)p, m, 0); }

int strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b)
{ while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, int n)
{ while (n && *a && *a == *b) a++, b++, n--; return n ? (unsigned char)*a - (unsigned char)*b : 0; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)); return r; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
void *memcpy(void *d, const void *s, int n)
{ char *dd = d; const char *ss = s; while (n--) *dd++ = *ss++; return d; }
void *memset(void *d, int c, int n) { char *dd = d; while (n--) *dd++ = c; return d; }

void puts_fd(int fd, const char *s) { write(fd, s, strlen(s)); }
void putnum(int fd, unsigned long n, int base, int width)
{
	char buf[16]; int i = sizeof buf;
	do { buf[--i] = "0123456789abcdef"[n % base]; n /= base; } while (n);
	while (sizeof buf - i < width) buf[--i] = (base == 8) ? '0' : ' ';
	write(fd, buf + i, sizeof buf - i);
}
