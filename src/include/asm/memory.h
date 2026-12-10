/*
 *  NOTE!!! memcpy(dest,src,n) assumes ds=es=normal data segment. This
 *  goes for all kernel functions (ds=es=kernel space, fs=local data,
 *  gs=null), as well as for all well-behaving user programs (ds=es=
 *  user data space). This is NOT a bug, as any user program that changes
 *  es deserves to die if it isn't careful.
 */
#define memcpy(dest,src,n) ({ \
void * _res = dest; \
({ long __fa0,__fa1,__fa2; __asm__ __volatile__("cld;rep;movsb" \
	:"=D" (__fa0),"=S" (__fa1),"=c" (__fa2):"0" ((long)((long)(_res))),"1" ((long)((long)(src))),"2" ((long)((long) (n))) \
	:"memory"); }); \
_res; \
})
