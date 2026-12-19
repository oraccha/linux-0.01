/*
 * x86.c - a small i386 user-mode interpreter for Linux 0.01 on wasm
 *
 * It runs 32-bit user code in the task's LDT segment: a user address is
 * an offset into the segment, the segment base is added and the result
 * goes through the kernel's own two-level page tables (the page
 * directory is at physical address 0), so demand paging and copy on
 * write are done by mm/memory.c as on a real 386.
 *
 * An instruction that faults is undone (registers restored) and
 * reported; the kernel fixes the page and the instruction runs again.
 * Memory writes are never made after a fault in the same instruction.
 * Flags are computed eagerly. No FPU, no 16-bit addressing, no
 * privileged instructions (those trap as on a real CPU at CPL 3).
 */
#include "x86.h"

#define F_CF	0x0001
#define F_PF	0x0004
#define F_AF	0x0010
#define F_ZF	0x0040
#define F_SF	0x0080
#define F_DF	0x0400
#define F_OF	0x0800
#define F_ARITH	(F_CF|F_PF|F_AF|F_ZF|F_SF|F_OF)
/* what popf may change at CPL 3 with IOPL 0 (TF is ignored) */
#define F_USER	(F_ARITH|F_DF)

enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };

#define PH(a) ((u8 *) (unsigned long) (a))

static struct x86_cpu *C;
static u32 R[8], EIP, FL;
static u32 sR[8], sFL;		/* register snapshot of this instruction */
static u32 istart;		/* its address */
static int fault, fault_code;
static int opsz, rep;
static int mod, reg, rm;
static u32 ea;

static void raise(int code)
{
	if (!fault) {
		fault = 1;
		fault_code = code;
	}
}

/* ---- memory: segment offset -> physical, through the page tables ---- */

#define TLBN 256
static u32 rtag[TLBN], roff[TLBN], wtag[TLBN], woff[TLBN];

static u32 walk(u32 va, int w)
{
	u32 lin, pde, pte, err, pa, i;

	if (fault)
		return 0;
	if (va >= C->limit) {
		raise(X86_GP);
		return 0;
	}
	lin = C->base + va;
	err = 4 | (w ? 2 : 0);
	pde = *(u32 *) PH((lin >> 22) << 2);
	if (!(pde & 1))
		goto pf;
	pte = *(u32 *) PH((pde & 0xfffff000) + ((lin >> 10) & 0xffc));
	if (!(pte & 1))
		goto pf;
	err |= 1;
	if (!(pde & pte & 4))
		goto pf;
	if (w && !(pde & pte & 2))
		goto pf;
	pa = pte & 0xfffff000;
	if (pa >= C->mem_end) {
		raise(X86_GP);
		return 0;
	}
	i = (va >> 12) & (TLBN - 1);
	rtag[i] = (va & 0xfffff000) | 1;
	roff[i] = pa - (va & 0xfffff000);
	if (w) {
		wtag[i] = rtag[i];
		woff[i] = roff[i];
	}
	return pa | (va & 0xfff);
pf:
	C->fault_addr = lin;
	C->fault_err = err;
	raise(X86_PF);
	return 0;
}

static inline u32 xr(u32 va)
{
	u32 i = (va >> 12) & (TLBN - 1);

	if (rtag[i] == ((va & 0xfffff000) | 1))
		return va + roff[i];
	return walk(va, 0);
}

static inline u32 xw(u32 va)
{
	u32 i = (va >> 12) & (TLBN - 1);

	if (wtag[i] == ((va & 0xfffff000) | 1))
		return va + woff[i];
	return walk(va, 1);
}

static u32 rd8(u32 va)
{
	u32 pa = xr(va);

	return fault ? 0 : *PH(pa);
}

static u32 rd16(u32 va)
{
	u32 pa;
	u16 v;

	if ((va & 0xfff) == 0xfff)
		return rd8(va) | rd8(va + 1) << 8;
	pa = xr(va);
	if (fault)
		return 0;
	__builtin_memcpy(&v, PH(pa), 2);
	return v;
}

static u32 rd32(u32 va)
{
	u32 pa, v;

	if ((va & 0xfff) > 0xffc)
		return rd8(va) | rd8(va + 1) << 8 |
			rd8(va + 2) << 16 | rd8(va + 3) << 24;
	pa = xr(va);
	if (fault)
		return 0;
	__builtin_memcpy(&v, PH(pa), 4);
	return v;
}

static void wr8(u32 va, u32 v)
{
	u32 pa;

	if (fault)
		return;
	pa = xw(va);
	if (!fault)
		*PH(pa) = v;
}

/* a write across a page boundary checks both pages before writing */
static void wrbytes(u32 va, u32 v, int n)
{
	int i;

	xw(va);
	xw(va + n - 1);
	for (i = 0; i < n && !fault; i++)
		*PH(xw(va + i)) = v >> (8 * i);
}

static void wr16(u32 va, u32 v)
{
	u32 pa;
	u16 x = v;

	if (fault)
		return;
	if ((va & 0xfff) == 0xfff) {
		wrbytes(va, v, 2);
		return;
	}
	pa = xw(va);
	if (!fault)
		__builtin_memcpy(PH(pa), &x, 2);
}

static void wr32(u32 va, u32 v)
{
	u32 pa;

	if (fault)
		return;
	if ((va & 0xfff) > 0xffc) {
		wrbytes(va, v, 4);
		return;
	}
	pa = xw(va);
	if (!fault)
		__builtin_memcpy(PH(pa), &v, 4);
}

static u32 rd(u32 va, int sz)
{
	return sz == 4 ? rd32(va) : sz == 2 ? rd16(va) : rd8(va);
}

static void wr(u32 va, int sz, u32 v)
{
	if (sz == 4)
		wr32(va, v);
	else if (sz == 2)
		wr16(va, v);
	else
		wr8(va, v);
}

static u32 fetch8(void)
{
	u32 v = rd8(EIP);

	EIP += 1;
	return v;
}

static u32 fetch16(void)
{
	u32 v = rd16(EIP);

	EIP += 2;
	return v;
}

static u32 fetch32(void)
{
	u32 v = rd32(EIP);

	EIP += 4;
	return v;
}

static u32 fetchsz(int sz)
{
	return sz == 4 ? fetch32() : sz == 2 ? fetch16() : fetch8();
}

/* ---- registers and operands ---- */

static u32 msk(int sz)
{
	return sz == 4 ? 0xffffffff : sz == 2 ? 0xffff : 0xff;
}

static u32 sgn(int sz)
{
	return sz == 4 ? 0x80000000 : sz == 2 ? 0x8000 : 0x80;
}

static u32 sext(u32 v, int sz)
{
	return sz == 1 ? (u32) (s8) v : sz == 2 ? (u32) (s16) v : v;
}

static u32 getreg(int r, int sz)
{
	if (sz == 4)
		return R[r];
	if (sz == 2)
		return R[r] & 0xffff;
	return r < 4 ? R[r] & 0xff : (R[r - 4] >> 8) & 0xff;
}

static void setreg(int r, int sz, u32 v)
{
	if (sz == 4)
		R[r] = v;
	else if (sz == 2)
		R[r] = (R[r] & 0xffff0000) | (v & 0xffff);
	else if (r < 4)
		R[r] = (R[r] & ~0xff) | (v & 0xff);
	else
		R[r - 4] = (R[r - 4] & ~0xff00) | ((v & 0xff) << 8);
}

static void modrm(void)
{
	u32 m = fetch8();

	mod = m >> 6;
	reg = (m >> 3) & 7;
	rm = m & 7;
	if (mod == 3)
		return;
	if (rm == 4) {
		u32 sib = fetch8(), base = sib & 7, idx = (sib >> 3) & 7;

		ea = idx == 4 ? 0 : R[idx] << (sib >> 6);
		if (base == 5 && mod == 0)
			ea += fetch32();
		else
			ea += R[base];
	} else if (rm == 5 && mod == 0)
		ea = fetch32();
	else
		ea = R[rm];
	if (mod == 1)
		ea += (s8) fetch8();
	else if (mod == 2)
		ea += fetch32();
}

static u32 getrm(int sz)
{
	return mod == 3 ? getreg(rm, sz) : rd(ea, sz);
}

static void setrm(int sz, u32 v)
{
	if (mod == 3)
		setreg(rm, sz, v);
	else
		wr(ea, sz, v);
}

static void pushsz(int sz, u32 v)
{
	R[ESP] -= sz;
	wr(R[ESP], sz, v);
}

static u32 pop(int sz)
{
	u32 v = rd(R[ESP], sz);

	R[ESP] += sz;
	return v;
}

/* ---- flags and arithmetic ---- */

static void szp(u32 r, int sz)
{
	FL &= ~(F_SF|F_ZF|F_PF);
	r &= msk(sz);
	if (!r)
		FL |= F_ZF;
	if (r & sgn(sz))
		FL |= F_SF;
	if (!__builtin_parity(r & 0xff))
		FL |= F_PF;
}

/* add or adc sbb and sub xor cmp, as in the opcode */
static u32 alu(int op, u32 a, u32 b, int sz)
{
	u32 m = msk(sz), s = sgn(sz), r = 0, c, f = 0;

	a &= m;
	b &= m;
	switch (op) {
	case 0:
	case 2:
		c = op == 2 ? FL & F_CF : 0;
		r = (a + b + c) & m;
		if (r < a || (c && r == a))
			f |= F_CF;
		if ((a ^ r) & (b ^ r) & s)
			f |= F_OF;
		f |= (a ^ b ^ r) & F_AF;
		break;
	case 3:
	case 5:
	case 7:
		c = op == 3 ? FL & F_CF : 0;
		r = (a - b - c) & m;
		if (a < b || (c && a == b))
			f |= F_CF;
		if ((a ^ b) & (a ^ r) & s)
			f |= F_OF;
		f |= (a ^ b ^ r) & F_AF;
		break;
	case 1:
		r = a | b;
		break;
	case 4:
		r = a & b;
		break;
	case 6:
		r = a ^ b;
		break;
	}
	FL = (FL & ~F_ARITH) | f;
	szp(r, sz);
	return r;
}

static u32 incdec(u32 a, int dec, int sz)
{
	u32 cf = FL & F_CF, r = alu(dec ? 5 : 0, a, 1, sz);

	FL = (FL & ~F_CF) | cf;
	return r;
}

static void set_cf_of(u32 cf, u32 of)
{
	FL = (FL & ~(F_CF|F_OF)) | (cf ? F_CF : 0) | (of ? F_OF : 0);
}

/* rol ror rcl rcr shl shr sal sar */
static u32 shift(int op, u32 a, u32 cnt, int sz)
{
	u32 m = msk(sz), bits = sz * 8, r, cf, c, n;
	s32 sa;

	cnt &= 31;
	if (!cnt)
		return a;
	a &= m;
	switch (op) {
	case 0:
		c = cnt % bits;
		r = c ? ((a << c) | (a >> (bits - c))) & m : a;
		cf = r & 1;
		set_cf_of(cf, ((r >> (bits - 1)) ^ cf) & 1);
		return r;
	case 1:
		c = cnt % bits;
		r = c ? ((a >> c) | (a << (bits - c))) & m : a;
		set_cf_of((r >> (bits - 1)) & 1,
			((r >> (bits - 1)) ^ (r >> (bits - 2))) & 1);
		return r;
	case 2:
		c = cnt % (bits + 1);
		cf = FL & F_CF;
		r = a;
		while (c--) {
			n = (r >> (bits - 1)) & 1;
			r = ((r << 1) | cf) & m;
			cf = n;
		}
		set_cf_of(cf, ((r >> (bits - 1)) ^ cf) & 1);
		return r;
	case 3:
		c = cnt % (bits + 1);
		cf = FL & F_CF;
		r = a;
		while (c--) {
			n = r & 1;
			r = (r >> 1) | (cf << (bits - 1));
			cf = n;
		}
		set_cf_of(cf, ((r >> (bits - 1)) ^ (r >> (bits - 2))) & 1);
		return r;
	case 4:
	case 6: {
		u64 t = (u64) a << cnt;

		r = t & m;
		cf = (t >> bits) & 1;
		set_cf_of(cf, ((r >> (bits - 1)) ^ cf) & 1);
		break;
	}
	case 5:
		r = cnt >= bits ? 0 : a >> cnt;
		cf = cnt > bits ? 0 : (a >> (cnt - 1)) & 1;
		set_cf_of(cf, (a >> (bits - 1)) & 1);
		break;
	default:
		sa = (s32) sext(a, sz);
		r = (u32) (sa >> cnt) & m;
		set_cf_of((sa >> (cnt - 1)) & 1, 0);
		break;
	}
	szp(r, sz);
	return r;
}

/* shld (right = 0) and shrd (right = 1) */
static u32 shxd(u32 d, u32 s, u32 c, int sz, int right)
{
	u32 r, cf;

	c &= 31;
	if (!c)
		return d;
	if (sz == 4) {
		if (right) {
			r = (d >> c) | (s << (32 - c));
			cf = (d >> (c - 1)) & 1;
		} else {
			r = (d << c) | (s >> (32 - c));
			cf = (d >> (32 - c)) & 1;
		}
	} else {
		u32 t;

		d &= 0xffff;
		s &= 0xffff;
		if (right) {
			t = (s << 16) | d;
			r = (t >> c) & 0xffff;
			cf = (t >> (c - 1)) & 1;
		} else {
			t = (d << 16) | s;
			r = ((t << c) >> 16) & 0xffff;
			cf = (t >> (32 - c)) & 1;
		}
	}
	set_cf_of(cf, (r ^ d) & sgn(sz));
	szp(r, sz);
	return r;
}

static u32 imul2(u32 a, u32 b, int sz)
{
	s64 p = (s64) (s32) sext(a, sz) * (s32) sext(b, sz);
	u32 r = (u32) p & msk(sz);
	int ov = p != (s64) (s32) sext(r, sz);

	set_cf_of(ov, ov);
	return r;
}

/* test not neg mul imul div idiv (f6/f7) */
static void grp3(int sz)
{
	u32 a, b;

	switch (reg) {
	case 0:
	case 1:
		a = getrm(sz);
		b = fetchsz(sz);
		alu(4, a, b, sz);
		return;
	case 2:
		setrm(sz, ~getrm(sz));
		return;
	case 3:
		a = getrm(sz);
		setrm(sz, alu(5, 0, a, sz));
		return;
	}
	b = getrm(sz);
	if (fault)
		return;
	switch (reg) {
	case 4:
		if (sz == 1) {
			u32 r = (R[EAX] & 0xff) * b;

			setreg(EAX, 2, r);
			set_cf_of(r >> 8, r >> 8);
		} else if (sz == 2) {
			u32 r = (R[EAX] & 0xffff) * b;

			setreg(EAX, 2, r);
			setreg(EDX, 2, r >> 16);
			set_cf_of(r >> 16, r >> 16);
		} else {
			u64 r = (u64) R[EAX] * b;

			R[EAX] = r;
			R[EDX] = r >> 32;
			set_cf_of(R[EDX], R[EDX]);
		}
		return;
	case 5:
		if (sz == 1) {
			s32 r = (s8) R[EAX] * (s8) b;

			setreg(EAX, 2, r);
			set_cf_of(r != (s8) r, r != (s8) r);
		} else if (sz == 2) {
			s32 r = (s16) R[EAX] * (s16) b;

			setreg(EAX, 2, r);
			setreg(EDX, 2, r >> 16);
			set_cf_of(r != (s16) r, r != (s16) r);
		} else {
			s64 r = (s64) (s32) R[EAX] * (s32) b;

			R[EAX] = r;
			R[EDX] = (u64) r >> 32;
			set_cf_of(r != (s32) r, r != (s32) r);
		}
		return;
	case 6:
		if (!b) {
			raise(X86_DE);
			return;
		}
		if (sz == 1) {
			u32 d = R[EAX] & 0xffff, q = d / b;

			if (q > 0xff) {
				raise(X86_DE);
				return;
			}
			setreg(EAX, 2, (d % b) << 8 | q);
		} else if (sz == 2) {
			u32 d = (R[EDX] & 0xffff) << 16 | (R[EAX] & 0xffff);
			u32 q = d / b;

			if (q > 0xffff) {
				raise(X86_DE);
				return;
			}
			setreg(EAX, 2, q);
			setreg(EDX, 2, d % b);
		} else {
			u64 d = (u64) R[EDX] << 32 | R[EAX], q = d / b;

			if (q > 0xffffffffULL) {
				raise(X86_DE);
				return;
			}
			R[EAX] = q;
			R[EDX] = d % b;
		}
		return;
	default: {
		s64 d, s = (s32) sext(b, sz), q, lo, hi;

		if (!s) {
			raise(X86_DE);
			return;
		}
		if (sz == 1) {
			d = (s16) R[EAX];
			lo = -128, hi = 127;
		} else if (sz == 2) {
			d = (s32) ((R[EDX] & 0xffff) << 16 | (R[EAX] & 0xffff));
			lo = -32768, hi = 32767;
		} else {
			d = (s64) ((u64) R[EDX] << 32 | R[EAX]);
			lo = -2147483648LL, hi = 2147483647LL;
			if (d == (s64) 0x8000000000000000ULL && s == -1) {
				raise(X86_DE);
				return;
			}
		}
		q = d / s;
		if (q < lo || q > hi) {
			raise(X86_DE);
			return;
		}
		if (sz == 1)
			setreg(EAX, 2, ((u32) (d % s) & 0xff) << 8 | (q & 0xff));
		else {
			setreg(EAX, sz, q);
			setreg(EDX, sz, d % s);
		}
	}
	}
}

static int cond(int c)
{
	int r = 0;

	switch (c >> 1) {
	case 0: r = FL & F_OF; break;
	case 1: r = FL & F_CF; break;
	case 2: r = FL & F_ZF; break;
	case 3: r = FL & (F_CF | F_ZF); break;
	case 4: r = FL & F_SF; break;
	case 5: r = FL & F_PF; break;
	case 6: r = !(FL & F_SF) != !(FL & F_OF); break;
	case 7: r = (FL & F_ZF) || (!(FL & F_SF) != !(FL & F_OF)); break;
	}
	return (c & 1) ? !r : !!r;
}

/* movs cmps stos lods scas, with rep */
static void strop(u32 op)
{
	int sz = (op & 1) ? opsz : 1;
	int d = (FL & F_DF) ? -sz : sz;
	int n = 0;
	u32 a, b;

	if (rep && R[ECX] == 0)
		return;
	for (;;) {
		switch (op) {
		case 0xa4: case 0xa5:
			a = rd(R[ESI], sz);
			wr(R[EDI], sz, a);
			R[ESI] += d;
			R[EDI] += d;
			break;
		case 0xa6: case 0xa7:
			a = rd(R[ESI], sz);
			b = rd(R[EDI], sz);
			alu(7, a, b, sz);
			R[ESI] += d;
			R[EDI] += d;
			break;
		case 0xaa: case 0xab:
			wr(R[EDI], sz, R[EAX]);
			R[EDI] += d;
			break;
		case 0xac: case 0xad:
			setreg(EAX, sz, rd(R[ESI], sz));
			R[ESI] += d;
			break;
		default:
			a = rd(R[EDI], sz);
			alu(7, R[EAX], a, sz);
			R[EDI] += d;
			break;
		}
		if (fault || !rep)
			return;
		R[ECX]--;
		/* keep what is done: a fault later restarts from here */
		sR[ECX] = R[ECX];
		sR[ESI] = R[ESI];
		sR[EDI] = R[EDI];
		if (!R[ECX])
			return;
		if ((op == 0xa6 || op == 0xa7 || op == 0xae || op == 0xaf) &&
		    (rep == 0xf3) != !!(FL & F_ZF))
			return;
		if (++n >= 4096) {	/* go on next time round */
			EIP = istart;
			return;
		}
	}
}

/* bt bts btr btc */
static void bitop(int kind, u32 off, int imm)
{
	int sz = opsz, bits = sz * 8;
	u32 a, bit, addr = ea;

	if (mod == 3 || imm)
		bit = off & (bits - 1);
	else {
		s32 o = (s32) sext(off, sz);

		addr += (o >> (sz == 4 ? 5 : 4)) * sz;
		bit = o & (bits - 1);
	}
	a = mod == 3 ? getreg(rm, sz) : rd(addr, sz);
	FL = (FL & ~F_CF) | ((a >> bit) & 1);
	if (!kind)
		return;
	if (kind == 1)
		a |= 1u << bit;
	else if (kind == 2)
		a &= ~(1u << bit);
	else
		a ^= 1u << bit;
	if (mod == 3)
		setreg(rm, sz, a);
	else
		wr(addr, sz, a);
}

static void bcd(u32 op)
{
	u32 al = R[EAX] & 0xff, cf = FL & F_CF, af = FL & F_AF;

	switch (op) {
	case 0x27:	/* daa */
		FL &= ~(F_CF | F_AF);
		if ((al & 0xf) > 9 || af) {
			setreg(EAX, 1, al + 6);
			FL |= F_AF | (cf || al + 6 > 0xff ? F_CF : 0);
		}
		if (al > 0x99 || cf) {
			setreg(EAX, 1, (R[EAX] & 0xff) + 0x60);
			FL |= F_CF;
		}
		szp(R[EAX], 1);
		break;
	case 0x2f:	/* das */
		FL &= ~(F_CF | F_AF);
		if ((al & 0xf) > 9 || af) {
			setreg(EAX, 1, al - 6);
			FL |= F_AF | (cf || al < 6 ? F_CF : 0);
		}
		if (al > 0x99 || cf) {
			setreg(EAX, 1, (R[EAX] & 0xff) - 0x60);
			FL |= F_CF;
		}
		szp(R[EAX], 1);
		break;
	case 0x37:	/* aaa */
		if ((al & 0xf) > 9 || af) {
			setreg(EAX, 2, R[EAX] + 0x106);
			FL |= F_AF | F_CF;
		} else
			FL &= ~(F_AF | F_CF);
		setreg(EAX, 1, R[EAX] & 0xf);
		break;
	default:	/* aas */
		if ((al & 0xf) > 9 || af) {
			setreg(EAX, 2, R[EAX] - 6);
			setreg(4, 1, (R[EAX] >> 8) - 1);
			FL |= F_AF | F_CF;
		} else
			FL &= ~(F_AF | F_CF);
		setreg(EAX, 1, R[EAX] & 0xf);
		break;
	}
}

/* ---- the two-byte opcodes (0f xx) ---- */

static int op0f(void)
{
	u32 op = fetch8(), a, b, c;

	if (fault)
		return 0;
	if (op >= 0x80 && op <= 0x8f) {
		a = fetchsz(opsz);
		if (cond(op & 15))
			EIP += sext(a, opsz);
		return 0;
	}
	if (op >= 0x90 && op <= 0x9f) {
		modrm();
		setrm(1, cond(op & 15));
		return 0;
	}
	switch (op) {
	case 0xa0: case 0xa8:		/* push fs, gs */
		pushsz(opsz, 0x17);
		break;
	case 0xa1: case 0xa9:		/* pop fs, gs */
		pop(opsz);
		break;
	case 0xa3: case 0xab: case 0xb3: case 0xbb:
		modrm();
		bitop((op >> 3) & 3, getreg(reg, opsz), 0);
		break;
	case 0xba:
		modrm();
		if (reg < 4) {
			raise(X86_UD);
			break;
		}
		bitop(reg - 4, fetch8(), 1);
		break;
	case 0xa4: case 0xa5: case 0xac: case 0xad:
		modrm();
		a = getrm(opsz);
		c = (op & 1) ? R[ECX] : fetch8();
		setrm(opsz, shxd(a, getreg(reg, opsz), c, opsz, op >= 0xac));
		break;
	case 0xaf:
		modrm();
		a = getrm(opsz);
		setreg(reg, opsz, imul2(getreg(reg, opsz), a, opsz));
		break;
	case 0xb2: case 0xb4: case 0xb5:	/* lss lfs lgs */
		modrm();
		if (mod == 3) {
			raise(X86_UD);
			break;
		}
		a = rd(ea, opsz);
		rd16(ea + opsz);
		setreg(reg, opsz, a);
		break;
	case 0xb6:
		modrm();
		setreg(reg, opsz, getrm(1));
		break;
	case 0xb7:
		modrm();
		setreg(reg, opsz, getrm(2));
		break;
	case 0xbe:
		modrm();
		setreg(reg, opsz, sext(getrm(1), 1));
		break;
	case 0xbf:
		modrm();
		setreg(reg, opsz, sext(getrm(2), 2));
		break;
	case 0xbc: case 0xbd:
		modrm();
		b = getrm(opsz);
		if (!b)
			FL |= F_ZF;
		else {
			FL &= ~F_ZF;
			setreg(reg, opsz, op == 0xbc ? __builtin_ctz(b) :
				31 - __builtin_clz(b));
		}
		break;
	default:
		raise(X86_UD);
		break;
	}
	return 0;
}

/* ---- one instruction ---- */

static int step(void)
{
	u32 op, a, b, c, sz;
	int i;

	istart = EIP;
	opsz = 4;
	rep = 0;
	for (i = 0; ; i++) {
		op = fetch8();
		if (fault)
			return 0;
		if (i > 14) {
			raise(X86_GP);
			return 0;
		}
		switch (op) {
		case 0x66:
			opsz = 2;
			continue;
		case 0xf2: case 0xf3:
			rep = op;
			continue;
		case 0xf0: case 0x26: case 0x2e: case 0x36:
		case 0x3e: case 0x64: case 0x65:
			continue;
		case 0x67:	/* 16-bit addressing: not used by gcc */
			raise(X86_UD);
			return 0;
		}
		break;
	}

	if (op < 0x40 && (op & 7) < 6) {	/* add or adc sbb and sub xor cmp */
		int aop = op >> 3;

		sz = (op & 1) ? opsz : 1;
		switch (op & 7) {
		case 0: case 1:
			modrm();
			a = getrm(sz);
			b = getreg(reg, sz);
			a = alu(aop, a, b, sz);
			if (aop != 7)
				setrm(sz, a);
			break;
		case 2: case 3:
			modrm();
			b = getrm(sz);
			a = alu(aop, getreg(reg, sz), b, sz);
			if (aop != 7)
				setreg(reg, sz, a);
			break;
		default:
			b = fetchsz(sz);
			a = alu(aop, getreg(EAX, sz), b, sz);
			if (aop != 7)
				setreg(EAX, sz, a);
			break;
		}
		return 0;
	}

	sz = (op & 1) ? opsz : 1;
	switch (op) {
	case 0x06: case 0x0e: case 0x16: case 0x1e:	/* push es cs ss ds */
		pushsz(opsz, op == 0x0e ? 0x0f : 0x17);
		break;
	case 0x07: case 0x17: case 0x1f:		/* pop es ss ds */
		pop(opsz);
		break;
	case 0x0f:
		return op0f();
	case 0x27: case 0x2f: case 0x37: case 0x3f:
		bcd(op);
		break;
	case 0x40: case 0x41: case 0x42: case 0x43:
	case 0x44: case 0x45: case 0x46: case 0x47:
		setreg(op & 7, opsz, incdec(getreg(op & 7, opsz), 0, opsz));
		break;
	case 0x48: case 0x49: case 0x4a: case 0x4b:
	case 0x4c: case 0x4d: case 0x4e: case 0x4f:
		setreg(op & 7, opsz, incdec(getreg(op & 7, opsz), 1, opsz));
		break;
	case 0x50: case 0x51: case 0x52: case 0x53:
	case 0x54: case 0x55: case 0x56: case 0x57:
		a = getreg(op & 7, opsz);
		pushsz(opsz, a);
		break;
	case 0x58: case 0x59: case 0x5a: case 0x5b:
	case 0x5c: case 0x5d: case 0x5e: case 0x5f:
		a = pop(opsz);
		setreg(op & 7, opsz, a);
		break;
	case 0x60:	/* pusha */
		a = R[ESP];
		for (i = 0; i < 8; i++)
			pushsz(opsz, i == ESP ? a : getreg(i, opsz));
		break;
	case 0x61:	/* popa */
		for (i = 7; i >= 0; i--) {
			a = pop(opsz);
			if (i != ESP)
				setreg(i, opsz, a);
		}
		break;
	case 0x62: {	/* bound */
		s32 x, lo, hi;

		modrm();
		if (mod == 3) {
			raise(X86_UD);
			break;
		}
		x = (s32) sext(getreg(reg, opsz), opsz);
		lo = (s32) sext(rd(ea, opsz), opsz);
		hi = (s32) sext(rd(ea + opsz, opsz), opsz);
		if (!fault && (x < lo || x > hi))
			raise(X86_BR);
		break;
	}
	case 0x68:
		pushsz(opsz, fetchsz(opsz));
		break;
	case 0x6a:
		pushsz(opsz, sext(fetch8(), 1));
		break;
	case 0x69: case 0x6b:
		modrm();
		a = getrm(opsz);
		b = op == 0x69 ? fetchsz(opsz) : sext(fetch8(), 1);
		setreg(reg, opsz, imul2(a, b, opsz));
		break;
	case 0x70: case 0x71: case 0x72: case 0x73:
	case 0x74: case 0x75: case 0x76: case 0x77:
	case 0x78: case 0x79: case 0x7a: case 0x7b:
	case 0x7c: case 0x7d: case 0x7e: case 0x7f:
		a = sext(fetch8(), 1);
		if (cond(op & 15))
			EIP += a;
		break;
	case 0x80: case 0x81: case 0x82: case 0x83:
		sz = op == 0x81 || op == 0x83 ? opsz : 1;
		modrm();
		a = getrm(sz);
		b = op == 0x81 ? fetchsz(sz) : sext(fetch8(), 1);
		a = alu(reg, a, b, sz);
		if (reg != 7)
			setrm(sz, a);
		break;
	case 0x84: case 0x85:
		modrm();
		alu(4, getrm(sz), getreg(reg, sz), sz);
		break;
	case 0x86: case 0x87:
		modrm();
		a = getrm(sz);
		b = getreg(reg, sz);
		setrm(sz, b);
		setreg(reg, sz, a);
		break;
	case 0x88: case 0x89:
		modrm();
		setrm(sz, getreg(reg, sz));
		break;
	case 0x8a: case 0x8b:
		modrm();
		setreg(reg, sz, getrm(sz));
		break;
	case 0x8c:	/* mov r/m, sreg */
		modrm();
		setrm(mod == 3 ? opsz : 2, reg == 1 ? 0x0f : 0x17);
		break;
	case 0x8d:
		modrm();
		if (mod == 3)
			raise(X86_UD);
		else
			setreg(reg, opsz, ea);
		break;
	case 0x8e:	/* mov sreg, r/m: one segment, nothing to load */
		modrm();
		getrm(2);
		break;
	case 0x8f:
		modrm();
		a = pop(opsz);
		setrm(opsz, a);
		break;
	case 0x90:
		break;
	case 0x91: case 0x92: case 0x93:
	case 0x94: case 0x95: case 0x96: case 0x97:
		a = getreg(op & 7, opsz);
		setreg(op & 7, opsz, getreg(EAX, opsz));
		setreg(EAX, opsz, a);
		break;
	case 0x98:
		if (opsz == 4)
			R[EAX] = (s16) R[EAX];
		else
			setreg(EAX, 2, (s8) R[EAX]);
		break;
	case 0x99:
		if (opsz == 4)
			R[EDX] = (s32) R[EAX] >> 31;
		else
			setreg(EDX, 2, (R[EAX] & 0x8000) ? 0xffff : 0);
		break;
	case 0x9b:	/* fwait */
		break;
	case 0x9c:
		pushsz(opsz, (FL & 0x00fcffff) | 2);
		break;
	case 0x9d:
		a = pop(opsz);
		FL = (FL & ~F_USER) | (a & F_USER);
		break;
	case 0x9e:	/* sahf */
		FL = (FL & ~0xd5) | ((R[EAX] >> 8) & 0xd5);
		break;
	case 0x9f:	/* lahf */
		setreg(4, 1, (FL & 0xd5) | 2);
		break;
	case 0xa0: case 0xa1:
		a = fetch32();
		setreg(EAX, sz, rd(a, sz));
		break;
	case 0xa2: case 0xa3:
		a = fetch32();
		wr(a, sz, R[EAX]);
		break;
	case 0xa4: case 0xa5: case 0xa6: case 0xa7:
	case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf:
		strop(op);
		break;
	case 0xa8: case 0xa9:
		b = fetchsz(sz);
		alu(4, getreg(EAX, sz), b, sz);
		break;
	case 0xb0: case 0xb1: case 0xb2: case 0xb3:
	case 0xb4: case 0xb5: case 0xb6: case 0xb7:
		setreg(op & 7, 1, fetch8());
		break;
	case 0xb8: case 0xb9: case 0xba: case 0xbb:
	case 0xbc: case 0xbd: case 0xbe: case 0xbf:
		setreg(op & 7, opsz, fetchsz(opsz));
		break;
	case 0xc0: case 0xc1:
		modrm();
		a = getrm(sz);
		c = fetch8();
		setrm(sz, shift(reg, a, c, sz));
		break;
	case 0xc2:
		c = fetch16();
		EIP = pop(opsz);
		R[ESP] += c;
		break;
	case 0xc3:
		EIP = pop(opsz);
		break;
	case 0xc4: case 0xc5:	/* les lds */
		modrm();
		if (mod == 3) {
			raise(X86_UD);
			break;
		}
		a = rd(ea, opsz);
		rd16(ea + opsz);
		setreg(reg, opsz, a);
		break;
	case 0xc6: case 0xc7:
		modrm();
		setrm(sz, fetchsz(sz));
		break;
	case 0xc8: {	/* enter */
		u32 n = fetch16(), lvl = fetch8() & 31, frame;

		pushsz(opsz, R[EBP]);
		frame = R[ESP];
		if (lvl) {
			for (i = 1; i < (int) lvl; i++) {
				R[EBP] -= opsz;
				pushsz(opsz, rd(R[EBP], opsz));
			}
			pushsz(opsz, frame);
		}
		setreg(EBP, opsz, frame);
		R[ESP] -= n;
		break;
	}
	case 0xc9:	/* leave */
		R[ESP] = R[EBP];
		setreg(EBP, opsz, pop(opsz));
		break;
	case 0xcc:
		return X86_INT3;
	case 0xcd:
		a = fetch8();
		if (fault)
			return 0;
		if (a == 0x80)
			return X86_SYSCALL;
		if (a == 3)
			return X86_INT3;
		if (a == 4)
			return X86_OVERFLOW;
		raise(X86_GP);	/* the other gates are not for CPL 3 */
		break;
	case 0xce:
		if (FL & F_OF)
			return X86_OVERFLOW;
		break;
	case 0xd0: case 0xd1: case 0xd2: case 0xd3:
		modrm();
		a = getrm(sz);
		c = op < 0xd2 ? 1 : R[ECX] & 0xff;
		setrm(sz, shift(reg, a, c, sz));
		break;
	case 0xd4:	/* aam */
		b = fetch8();
		if (!b) {
			raise(X86_DE);
			break;
		}
		a = R[EAX] & 0xff;
		setreg(EAX, 2, (a / b) << 8 | (a % b));
		szp(R[EAX], 1);
		break;
	case 0xd5:	/* aad */
		b = fetch8();
		setreg(EAX, 2, ((R[EAX] & 0xff) + ((R[EAX] >> 8) & 0xff) * b) & 0xff);
		szp(R[EAX], 1);
		break;
	case 0xd7:	/* xlat */
		setreg(EAX, 1, rd8(R[EBX] + (R[EAX] & 0xff)));
		break;
	case 0xd8: case 0xd9: case 0xda: case 0xdb:
	case 0xdc: case 0xdd: case 0xde: case 0xdf:
		raise(X86_NM);
		break;
	case 0xe0: case 0xe1: case 0xe2:	/* loopne loope loop */
		a = sext(fetch8(), 1);
		R[ECX]--;
		if (R[ECX] && (op == 0xe2 || !(FL & F_ZF) == (op == 0xe0)))
			EIP += a;
		break;
	case 0xe3:
		a = sext(fetch8(), 1);
		if (!R[ECX])
			EIP += a;
		break;
	case 0xe8:
		a = fetchsz(opsz);
		pushsz(opsz, EIP);
		EIP += sext(a, opsz);
		break;
	case 0xe9:
		a = fetchsz(opsz);
		EIP += sext(a, opsz);
		break;
	case 0xeb:
		a = sext(fetch8(), 1);
		EIP += a;
		break;
	case 0xf5:
		FL ^= F_CF;
		break;
	case 0xf6: case 0xf7:
		modrm();
		grp3(sz);
		break;
	case 0xf8:
		FL &= ~F_CF;
		break;
	case 0xf9:
		FL |= F_CF;
		break;
	case 0xfc:
		FL &= ~F_DF;
		break;
	case 0xfd:
		FL |= F_DF;
		break;
	case 0xfe:
		modrm();
		if (reg > 1) {
			raise(X86_UD);
			break;
		}
		setrm(1, incdec(getrm(1), reg, 1));
		break;
	case 0xff:
		modrm();
		switch (reg) {
		case 0: case 1:
			setrm(opsz, incdec(getrm(opsz), reg, opsz));
			break;
		case 2:
			a = getrm(opsz);
			pushsz(opsz, EIP);
			EIP = a;
			break;
		case 4:
			EIP = getrm(opsz);
			break;
		case 6:
			a = getrm(opsz);
			pushsz(opsz, a);
			break;
		case 3: case 5:		/* far call, far jmp */
			raise(X86_GP);
			break;
		default:
			raise(X86_UD);
			break;
		}
		break;
	/* privileged at CPL 3: in/out, hlt, cli/sti, iret, far transfers */
	case 0x6c: case 0x6d: case 0x6e: case 0x6f:
	case 0xe4: case 0xe5: case 0xe6: case 0xe7:
	case 0xec: case 0xed: case 0xee: case 0xef:
	case 0xf4: case 0xfa: case 0xfb: case 0xcf:
	case 0x9a: case 0xea: case 0xca: case 0xcb:
		raise(X86_GP);
		break;
	default:
		raise(X86_UD);
		break;
	}
	return 0;
}

int x86_run(struct x86_cpu *cpu, int budget)
{
	int i, ret = X86_BUDGET;

	C = cpu;
	for (i = 0; i < 8; i++)
		R[i] = cpu->regs[i];
	EIP = cpu->eip;
	FL = cpu->eflags;
	for (i = 0; i < TLBN; i++)
		rtag[i] = wtag[i] = 0;
	fault = 0;
	while (budget-- > 0) {
		for (i = 0; i < 8; i++)
			sR[i] = R[i];
		sFL = FL;
		ret = step();
		if (fault) {
			for (i = 0; i < 8; i++)
				R[i] = sR[i];
			FL = sFL;
			EIP = istart;
			ret = fault_code;
			break;
		}
		if (ret)
			break;
	}
	cpu->trap_eip = istart;
	for (i = 0; i < 8; i++)
		cpu->regs[i] = R[i];
	cpu->eip = EIP;
	cpu->eflags = FL;
	return ret;
}
