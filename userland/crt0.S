/* Entry for Linux 0.01 a.out (ZMAGIC) programs.
 * execve leaves esp pointing at: argc, argv, envp  (see create_tables) */
	.text
	.globl _start
_start:
	call main
	pushl %eax
	call exit
1:	jmp 1b
