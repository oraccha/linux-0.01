/*
 * wasm: %fs held the user data segment while in the kernel. Here a user
 * address is a segment offset that wasm/arch.c turns into a physical
 * address by walking the page tables, exactly as the MMU would (and
 * faulting pages in with do_no_page(), as a kernel-mode fault would).
 * Kernel threads (init before its exec) use kernel addresses instead,
 * the way 0.01 ran init with fs pointing at kernel space.
 */
#ifndef _WASM_ASM_SEGMENT_H
#define _WASM_ASM_SEGMENT_H

extern unsigned long wasm_get_fs(unsigned long addr, int size);
extern void wasm_put_fs(unsigned long addr, int size, unsigned long val);

static inline unsigned char get_fs_byte(const char * addr)
{
	return wasm_get_fs((unsigned long) addr, 1);
}

static inline unsigned short get_fs_word(const unsigned short *addr)
{
	return wasm_get_fs((unsigned long) addr, 2);
}

static inline unsigned long get_fs_long(const unsigned long *addr)
{
	return wasm_get_fs((unsigned long) addr, 4);
}

static inline void put_fs_byte(char val,char *addr)
{
	wasm_put_fs((unsigned long) addr, 1, (unsigned char) val);
}

static inline void put_fs_word(short val,short * addr)
{
	wasm_put_fs((unsigned long) addr, 2, (unsigned short) val);
}

static inline void put_fs_long(unsigned long val,unsigned long * addr)
{
	wasm_put_fs((unsigned long) addr, 4, val);
}

#endif
