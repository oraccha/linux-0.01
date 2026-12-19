/*
 * This function is used through-out the kernel (includeinh mm and fs)
 * to indicate a major problem.
 */
#include <linux/kernel.h>

#ifdef __wasm__
void panic(const char * s)
#else
volatile void panic(const char * s)
#endif
{
	printk("Kernel panic: %s\n\r",s);
#ifdef __wasm__
	{	/* tell the host, which stops; a busy loop would hang the page */
		extern void wasm_halt(void);
		wasm_halt();
	}
#endif
	for(;;);
}
