/* Tiny libc for Linux 0.01 user programs (int $0x80, numbers from unistd.h) */
#ifndef LIB_H
#define LIB_H
#define NULL ((void *)0)
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000

int exit(int);
int fork(void);
int read(int, void *, int);
int write(int, const void *, int);
int open(const char *, int, int);
int close(int);
int waitpid(int, int *, int);
int execve(const char *, char **, char **);
int chdir(const char *);
int mkdir(const char *, int);
int unlink(const char *);
int getpid(void);
int sync(void);
int stat(const char *, void *);
int time(long *);
int brk(void *);

int strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, int);
char *strcpy(char *, const char *);
char *strcat(char *, const char *);
void *memcpy(void *, const void *, int);
void puts_fd(int, const char *);
void putnum(int fd, unsigned long n, int base, int width);
extern int errno;

struct stat {
	unsigned short st_dev;
	unsigned short st_ino;
	unsigned short st_mode;
	unsigned char st_nlink;
	unsigned short st_uid;
	unsigned char st_gid;
	unsigned short st_rdev;
	long st_size;
	long st_atime, st_mtime, st_ctime;
};
#endif
