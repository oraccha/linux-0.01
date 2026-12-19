/*
 * 'kernel.h' contains some often-used function prototypes etc
 */
void verify_area(void * addr,int count);
#ifdef __wasm__
void panic(const char * str);	/* clang: volatile void is a type of its own */
#else
volatile void panic(const char * str);
#endif
int printf(const char * fmt, ...);
int printk(const char * fmt, ...);
int tty_write(unsigned ch,char * buf,int count);
