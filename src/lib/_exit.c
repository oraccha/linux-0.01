#define __LIBRARY__
#include <unistd.h>

volatile void _exit(int exit_code)
{
#ifdef __wasm__
	wasm_ksyscall(__NR_exit,exit_code,0,0);
#else
	__asm__("int $0x80"::"a" (__NR_exit),"b" (exit_code));
#endif
}
