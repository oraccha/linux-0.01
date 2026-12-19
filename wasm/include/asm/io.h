/*
 * wasm: there are no I/O ports. The few devices the kernel still pokes
 * directly (the VGA CRTC for the cursor and screen origin, the PIC, the
 * PIT) are handed to the JS host, which keeps the CRTC registers so it
 * can draw the screen.
 */
#ifndef _WASM_ASM_IO_H
#define _WASM_ASM_IO_H

extern void host_outb(int port, int value)
	__attribute__((import_module("host"), import_name("outb")));
extern int host_inb(int port)
	__attribute__((import_module("host"), import_name("inb")));

#define outb(value,port) host_outb((port),(value))
#define inb(port) ((unsigned char) host_inb(port))
#define outb_p(value,port) outb(value,port)
#define inb_p(port) inb(port)

#endif
