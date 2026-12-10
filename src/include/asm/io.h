#define outb(value,port) \
__asm__ __volatile__("outb %%al,%%dx"::"a" (value),"d" (port):"memory")


#define inb(port) ({ \
unsigned char _v; \
__asm__ __volatile__("inb %%dx,%%al":"=a" (_v):"d" (port):"memory"); \
_v; \
})

#define outb_p(value,port) \
__asm__ __volatile__("outb %%al,%%dx\n" \
		"\tjmp 1f\n" \
		"1:\tjmp 1f\n" \
		"1:"::"a" (value),"d" (port):"memory")

#define inb_p(port) ({ \
unsigned char _v; \
__asm__ __volatile__("inb %%dx,%%al\n" \
	"\tjmp 1f\n" \
	"1:\tjmp 1f\n" \
	"1:":"=a" (_v):"d" (port):"memory"); \
_v; \
})
