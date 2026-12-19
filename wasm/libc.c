/*
 * libc.c - the string functions of include/string.h, in C for wasm
 * (the originals are i386 inline assembly). memcpy, memmove and memset
 * become the bulk-memory instructions.
 */
typedef unsigned int size_t;

void * memcpy(void * dest, const void * src, size_t n)
{
	return __builtin_memcpy(dest, src, n);
}

void * memmove(void * dest, const void * src, size_t n)
{
	return __builtin_memmove(dest, src, n);
}

void * memset(void * s, int c, size_t n)
{
	return __builtin_memset(s, c, n);
}

int memcmp(const void * cs, const void * ct, int count)
{
	const unsigned char * a = cs, * b = ct;

	for (; count > 0; count--, a++, b++)
		if (*a != *b)
			return *a < *b ? -1 : 1;
	return 0;
}

void * memchr(const void * cs, char c, int count)
{
	const char * p = cs;

	for (; count > 0; count--, p++)
		if (*p == c)
			return (void *) p;
	return 0;
}

int strlen(const char * s)
{
	const char * p = s;

	while (*p)
		p++;
	return p - s;
}

char * strcpy(char * dest, const char * src)
{
	char * d = dest;

	while ((*d++ = *src++))
		;
	return dest;
}

char * strncpy(char * dest, const char * src, int count)
{
	char * d = dest;

	for (; count > 0 && *src; count--)
		*d++ = *src++;
	for (; count > 0; count--)
		*d++ = 0;
	return dest;
}

char * strcat(char * dest, const char * src)
{
	strcpy(dest + strlen(dest), src);
	return dest;
}

char * strncat(char * dest, const char * src, int count)
{
	char * d = dest + strlen(dest);

	for (; count > 0 && *src; count--)
		*d++ = *src++;
	*d = 0;
	return dest;
}

int strcmp(const char * cs, const char * ct)
{
	for (; *cs == *ct; cs++, ct++)
		if (!*cs)
			return 0;
	return *(signed char *) cs < *(signed char *) ct ? -1 : 1;
}

int strncmp(const char * cs, const char * ct, int count)
{
	for (; count > 0; count--, cs++, ct++) {
		if (*cs != *ct)
			return *(signed char *) cs < *(signed char *) ct ? -1 : 1;
		if (!*cs)
			break;
	}
	return 0;
}

char * strchr(const char * s, char c)
{
	for (; *s != c; s++)
		if (!*s)
			return 0;
	return (char *) s;
}

char * strrchr(const char * s, char c)
{
	const char * r = 0;

	do
		if (*s == c)
			r = s;
	while (*s++);
	return (char *) r;
}
