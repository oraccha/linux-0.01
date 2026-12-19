#ifndef _HEAD_H
#define _HEAD_H

typedef struct desc_struct {
	unsigned long a,b;
} desc_table[256];

#ifdef __wasm__
/* the page directory is at physical address 0, as head.s put it */
#define pg_dir (*(unsigned long (*)[1024]) 0)
#else
extern unsigned long pg_dir[1024];
#endif
extern desc_table idt,gdt;

#define GDT_NUL 0
#define GDT_CODE 1
#define GDT_DATA 2
#define GDT_TMP 3

#define LDT_NUL 0
#define LDT_CODE 1
#define LDT_DATA 2

#endif
