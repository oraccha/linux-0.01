/*
 * wasm: no IDT, GDT selectors or privilege levels. Interrupts are only
 * taken at points the arch code chooses (between user instruction
 * slices and in the idle loop), so cli/sti have nothing to do.
 */
#ifndef _WASM_ASM_SYSTEM_H
#define _WASM_ASM_SYSTEM_H

#define sti() do { } while (0)
#define cli() do { } while (0)
#define nop() do { } while (0)

#define set_intr_gate(n,addr) do { } while (0)
#define set_trap_gate(n,addr) do { } while (0)
#define set_system_gate(n,addr) do { } while (0)

#define _set_seg_desc(gate_addr,type,dpl,base,limit) {\
	*(gate_addr) = ((base) & 0xff000000) | \
		(((base) & 0x00ff0000)>>16) | \
		((limit) & 0xf0000) | \
		((dpl)<<13) | \
		(0x00408000) | \
		((type)<<8); \
	*((gate_addr)+1) = (((base) & 0x0000ffff)<<16) | \
		((limit) & 0x0ffff); }

#define set_tss_desc(n,addr) do { } while (0)
#define set_ldt_desc(n,addr) do { } while (0)

#endif
