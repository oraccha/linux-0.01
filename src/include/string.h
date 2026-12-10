#ifndef _STRING_H_
#define _STRING_H_

#ifndef NULL
#define NULL ((void *) 0)
#endif

#ifndef _SIZE_T
#define _SIZE_T
typedef unsigned int size_t;
#endif

extern char * strerror(int errno);

/*
 * This string-include defines all string functions as inline
 * functions. Use gcc. It also assumes ds=es=data space, this should be
 * normal. Most of the string-functions are rather heavily hand-optimized,
 * see especially strtok,strstr,str[c]spn. They should work, but are not
 * very easy to understand. Everything is done entirely within the register
 * set, making the functions fast and clean. String instructions have been
 * used through-out, making for "slightly" unclear code :-)
 *
 *		(C) 1991 Linus Torvalds
 */
 
extern inline char * strcpy(char * dest,const char *src)
{
({ long __fa0,__fa1; __asm__ __volatile__("cld\n"
	"1:\tlodsb\n\t"
	"stosb\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b"
	:"=S" (__fa0),"=D" (__fa1):"0" ((long)(src)),"1" ((long)(dest)):"ax","memory"); });
return dest;
}

extern inline char * strncpy(char * dest,const char *src,int count)
{
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld\n"
	"1:\tdecl %5\n\t"
	"js 2f\n\t"
	"lodsb\n\t"
	"stosb\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b\n\t"
	"rep\n\t"
	"stosb\n"
	"2:"
	:"=S" (__fa0),"=D" (__fa1),"=c" (__fa2):"0" ((long)(src)),"1" ((long)(dest)),"2" ((long)(count)):"ax","memory"); });
return dest;
}

extern inline char * strcat(char * dest,const char * src)
{
({ long __fa0,__fa1,__fa2,__fa3; __asm__ __volatile__("cld\n\t"
	"repne\n\t"
	"scasb\n\t"
	"decl %5\n"
	"1:\tlodsb\n\t"
	"stosb\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b"
	:"=S" (__fa0),"=D" (__fa1),"=a" (__fa2),"=c" (__fa3):"0" ((long)(src)),"1" ((long)(dest)),"2" ((long)(0)),"3" ((long)(0xffffffff)):"memory"); });
return dest;
}

extern inline char * strncat(char * dest,const char * src,int count)
{
({ long __fa0,__fa1,__fa2,__fa3; __asm__ __volatile__("cld\n\t"
	"repne\n\t"
	"scasb\n\t"
	"decl %5\n\t"
	"movl %8,%7\n"
	"1:\tdecl %7\n\t"
	"js 2f\n\t"
	"lodsb\n\t"
	"stosb\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b\n"
	"2:\txorl %6,%6\n\t"
	"stosb"
	:"=S" (__fa0),"=D" (__fa1),"=a" (__fa2),"=c" (__fa3):"0" ((long)(src)),"1" ((long)(dest)),"2" ((long)(0)),"3" ((long)(0xffffffff)),"g" (count)
	:"memory"); });
return dest;
}

extern inline int strcmp(const char * cs,const char * ct)
{
register int __res __asm__("ax");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n"
	"1:\tlodsb\n\t"
	"scasb\n\t"
	"jne 2f\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b\n\t"
	"xorl %%eax,%%eax\n\t"
	"jmp 3f\n"
	"2:\tmovl $1,%%eax\n\t"
	"jl 3f\n\t"
	"negl %%eax\n"
	"3:"
	:"=a" (__res),"=D" (__fa0),"=S" (__fa1):"1" ((long)(cs)),"2" ((long)(ct)):"memory"); });
return __res;
}

extern inline int strncmp(const char * cs,const char * ct,int count)
{
register int __res __asm__("ax");
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld\n"
	"1:\tdecl %6\n\t"
	"js 2f\n\t"
	"lodsb\n\t"
	"scasb\n\t"
	"jne 3f\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b\n"
	"2:\txorl %%eax,%%eax\n\t"
	"jmp 4f\n"
	"3:\tmovl $1,%%eax\n\t"
	"jl 4f\n\t"
	"negl %%eax\n"
	"4:"
	:"=a" (__res),"=D" (__fa0),"=S" (__fa1),"=c" (__fa2):"1" ((long)(cs)),"2" ((long)(ct)),"3" ((long)(count)):"memory"); });
return __res;
}

extern inline char * strchr(const char * s,char c)
{
register char * __res __asm__("ax");
({ long __fa0; __asm__ __volatile__("cld\n\t"
	"movb %%al,%%ah\n"
	"1:\tlodsb\n\t"
	"cmpb %%ah,%%al\n\t"
	"je 2f\n\t"
	"testb %%al,%%al\n\t"
	"jne 1b\n\t"
	"movl $1,%2\n"
	"2:\tmovl %2,%0\n\t"
	"decl %0"
	:"=a" (__res),"=S" (__fa0):"1" ((long)(s)),"0" (c):"memory"); });
return __res;
}

extern inline char * strrchr(const char * s,char c)
{
register char * __res __asm__("dx");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t"
	"movb %%al,%%ah\n"
	"1:\tlodsb\n\t"
	"cmpb %%ah,%%al\n\t"
	"jne 2f\n\t"
	"movl %%esi,%0\n\t"
	"decl %0\n"
	"2:\ttestb %%al,%%al\n\t"
	"jne 1b"
	:"=d" (__res),"=S" (__fa0),"=a" (__fa1):"0" (0),"1" ((long)(s)),"2" ((long)(c)):"memory"); });
return __res;
}

extern inline int strspn(const char * cs, const char * ct)
{
register char * __res __asm__("si");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t"
	"movl %6,%%edi\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %%ecx\n\t"
	"decl %%ecx\n\t"
	"movl %%ecx,%%edx\n"
	"1:\tlodsb\n\t"
	"testb %%al,%%al\n\t"
	"je 2f\n\t"
	"movl %6,%%edi\n\t"
	"movl %%edx,%%ecx\n\t"
	"repne\n\t"
	"scasb\n\t"
	"je 1b\n"
	"2:\tdecl %0"
	:"=S" (__res),"=a" (__fa0),"=c" (__fa1):"1" ((long)(0)),"2" ((long)(0xffffffff)),"0" (cs),"g" (ct)
	:"dx","di","memory"); });
return __res-cs;
}

extern inline int strcspn(const char * cs, const char * ct)
{
register char * __res __asm__("si");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t"
	"movl %6,%%edi\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %%ecx\n\t"
	"decl %%ecx\n\t"
	"movl %%ecx,%%edx\n"
	"1:\tlodsb\n\t"
	"testb %%al,%%al\n\t"
	"je 2f\n\t"
	"movl %6,%%edi\n\t"
	"movl %%edx,%%ecx\n\t"
	"repne\n\t"
	"scasb\n\t"
	"jne 1b\n"
	"2:\tdecl %0"
	:"=S" (__res),"=a" (__fa0),"=c" (__fa1):"1" ((long)(0)),"2" ((long)(0xffffffff)),"0" (cs),"g" (ct)
	:"dx","di","memory"); });
return __res-cs;
}

extern inline char * strpbrk(const char * cs,const char * ct)
{
register char * __res __asm__("si");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t"
	"movl %6,%%edi\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %%ecx\n\t"
	"decl %%ecx\n\t"
	"movl %%ecx,%%edx\n"
	"1:\tlodsb\n\t"
	"testb %%al,%%al\n\t"
	"je 2f\n\t"
	"movl %6,%%edi\n\t"
	"movl %%edx,%%ecx\n\t"
	"repne\n\t"
	"scasb\n\t"
	"jne 1b\n\t"
	"decl %0\n\t"
	"jmp 3f\n"
	"2:\txorl %0,%0\n"
	"3:"
	:"=S" (__res),"=a" (__fa0),"=c" (__fa1):"1" ((long)(0)),"2" ((long)(0xffffffff)),"0" (cs),"g" (ct)
	:"dx","di","memory"); });
return __res;
}

extern inline char * strstr(const char * cs,const char * ct)
{
register char * __res __asm__("ax");
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t" \
	"movl %6,%%edi\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %%ecx\n\t"
	"decl %%ecx\n\t"	/* NOTE! This also sets Z if searchstring='' */
	"movl %%ecx,%%edx\n"
	"1:\tmovl %6,%%edi\n\t"
	"movl %%esi,%%eax\n\t"
	"movl %%edx,%%ecx\n\t"
	"repe\n\t"
	"cmpsb\n\t"
	"je 2f\n\t"		/* also works for empty string, see above */
	"xchgl %%eax,%%esi\n\t"
	"incl %%esi\n\t"
	"cmpb $0,-1(%%eax)\n\t"
	"jne 1b\n\t"
	"xorl %%eax,%%eax\n\t"
	"2:"
	:"=a" (__res),"=c" (__fa0),"=S" (__fa1):"0" (0),"1" ((long)(0xffffffff)),"2" ((long)(cs)),"g" (ct)
	:"dx","di","memory"); });
return __res;
}

extern inline int strlen(const char * s)
{
register int __res __asm__("cx");
({ long __fa0; __asm__ __volatile__("cld\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %0\n\t"
	"decl %0"
	:"=c" (__res),"=D" (__fa0):"1" ((long)(s)),"a" (0),"0" (0xffffffff):"memory"); });
return __res;
}

extern char * ___strtok;

extern inline char * strtok(char * s,const char * ct)
{
register char * __res __asm__("si");
__asm__("testl %1,%1\n\t"
	"jne 1f\n\t"
	"testl %0,%0\n\t"
	"je 8f\n\t"
	"movl %0,%1\n"
	"1:\txorl %0,%0\n\t"
	"movl $-1,%%ecx\n\t"
	"xorl %%eax,%%eax\n\t"
	"cld\n\t"
	"movl %4,%%edi\n\t"
	"repne\n\t"
	"scasb\n\t"
	"notl %%ecx\n\t"
	"decl %%ecx\n\t"
	"je 7f\n\t"			/* empty delimeter-string */
	"movl %%ecx,%%edx\n"
	"2:\tlodsb\n\t"
	"testb %%al,%%al\n\t"
	"je 7f\n\t"
	"movl %4,%%edi\n\t"
	"movl %%edx,%%ecx\n\t"
	"repne\n\t"
	"scasb\n\t"
	"je 2b\n\t"
	"decl %1\n\t"
	"cmpb $0,(%1)\n\t"
	"je 7f\n\t"
	"movl %1,%0\n"
	"3:\tlodsb\n\t"
	"testb %%al,%%al\n\t"
	"je 5f\n\t"
	"movl %4,%%edi\n\t"
	"movl %%edx,%%ecx\n\t"
	"repne\n\t"
	"scasb\n\t"
	"jne 3b\n\t"
	"decl %1\n\t"
	"cmpb $0,(%1)\n\t"
	"je 5f\n\t"
	"movb $0,(%1)\n\t"
	"incl %1\n\t"
	"jmp 6f\n"
	"5:\txorl %1,%1\n"
	"6:\tcmpb $0,(%0)\n\t"
	"jne 7f\n\t"
	"xorl %0,%0\n"
	"7:\ttestl %0,%0\n\t"
	"jne 8f\n\t"
	"movl %0,%1\n"
	"8:"
	:"=b" (__res),"=S" (___strtok)
	:"0" (___strtok),"1" (s),"g" (ct)
	:"ax","cx","dx","di");
return __res;
}

extern inline void * memcpy(void * dest,const void * src, int n)
{
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld\n\t"
	"rep\n\t"
	"movsb"
	:"=c" (__fa0),"=S" (__fa1),"=D" (__fa2):"0" ((long)(n)),"1" ((long)(src)),"2" ((long)(dest))
	:"memory"); });
return dest;
}

extern inline void * memmove(void * dest,const void * src, int n)
{
if (dest<src)
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld\n\t"
	"rep\n\t"
	"movsb"
	:"=c" (__fa0),"=S" (__fa1),"=D" (__fa2):"0" ((long)(n)),"1" ((long)(src)),"2" ((long)(dest))
	:"memory"); });
else
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("std\n\t"
	"rep\n\t"
	"movsb\n\t"
	"cld"
	:"=c" (__fa0),"=S" (__fa1),"=D" (__fa2):"0" ((long)(n)),"1" ((long)(src+n-1)),"2" ((long)(dest+n-1))
	:"memory"); });
return dest;
}

extern inline int memcmp(const void * cs,const void * ct,int count)
{
register int __res __asm__("ax");
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld\n\t"
	"repe\n\t"
	"cmpsb\n\t"
	"je 1f\n\t"
	"movl $1,%%eax\n\t"
	"jl 1f\n\t"
	"negl %%eax\n"
	"1:"
	:"=a" (__res),"=D" (__fa0),"=S" (__fa1),"=c" (__fa2):"0" (0),"1" ((long)(cs)),"2" ((long)(ct)),"3" ((long)(count))
	:"memory"); });
return __res;
}

extern inline void * memchr(const void * cs,char c,int count)
{
register void * __res __asm__("di");
if (!count)
	return NULL;
({ long __fa0; __asm__ __volatile__("cld\n\t"
	"repne\n\t"
	"scasb\n\t"
	"je 1f\n\t"
	"movl $1,%0\n"
	"1:\tdecl %0"
	:"=D" (__res),"=c" (__fa0):"a" (c),"D" (cs),"1" ((long)(count))
	:"memory"); });
return __res;
}

extern inline void * memset(void * s,char c,int count)
{
({ long __fa0,__fa1; __asm__ __volatile__("cld\n\t"
	"rep\n\t"
	"stosb"
	:"=D" (__fa0),"=c" (__fa1):"a" (c),"0" ((long)(s)),"1" ((long)(count))
	:"memory"); });
return s;
}

#endif
