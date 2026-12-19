#!/bin/sh
# Build Linux 0.01 for WebAssembly: wasm/linux.wasm
#
# The kernel's C sources are compiled as they are (the wasm changes are
# under #ifdef __wasm__), with the assembly parts replaced by wasm/*.c.
# Needs clang with the wasm32 target (Homebrew llvm) and wasm-ld (or the
# rust-lld that rustup installs, which is wasm-ld under another name).
set -e
cd "$(dirname "$0")"
CC=${CC:-$(brew --prefix llvm 2>/dev/null)/bin/clang}
[ -x "$CC" ] || CC=clang
if [ -z "$WASM_LD" ]; then
	WASM_LD=$(command -v wasm-ld || true)
	[ -n "$WASM_LD" ] || WASM_LD=$(ls ~/.rustup/toolchains/*/lib/rustlib/*/bin/rust-lld 2>/dev/null | head -1)
fi
case "$WASM_LD" in *rust-lld) LDFLAVOR="-flavor wasm";; *) LDFLAVOR=;; esac

CFLAGS="--target=wasm32 -O2 -std=gnu89 -ffreestanding -fno-builtin -nostdinc
	-mbulk-memory -fno-strict-aliasing -fno-delete-null-pointer-checks
	-Iinclude -I../src/include
	-Wno-implicit-int -Wno-implicit-function-declaration -Wno-int-conversion
	-Wno-incompatible-library-redeclaration -Wno-main-return-type
	-Wno-parentheses -Wno-dangling-else -Wno-pointer-sign
	-Wno-incompatible-pointer-types -Wno-return-type -Wno-unused-value
	-Wno-shift-op-parentheses -Wno-builtin-requires-header
	-Wno-deprecated-non-prototype -Wno-qualified-void-return-type"

SRCS="init/main.c
	kernel/sched.c kernel/fork.c kernel/exit.c kernel/panic.c
	kernel/printk.c kernel/vsprintf.c kernel/sys.c kernel/traps.c
	kernel/tty_io.c kernel/console.c kernel/serial.c kernel/hd.c
	kernel/mktime.c
	mm/memory.c
	fs/open.c fs/read_write.c fs/inode.c fs/file_table.c fs/buffer.c
	fs/super.c fs/block_dev.c fs/char_dev.c fs/file_dev.c fs/stat.c
	fs/exec.c fs/pipe.c fs/namei.c fs/bitmap.c fs/fcntl.c fs/ioctl.c
	fs/tty_ioctl.c fs/truncate.c
	lib/ctype.c lib/errno.c lib/_exit.c lib/close.c lib/dup.c
	lib/execve.c lib/open.c lib/setsid.c lib/wait.c lib/write.c"

mkdir -p build
OBJS=
for f in $SRCS; do
	o=build/$(echo "$f" | tr / _ | sed 's/\.c$/.o/')
	$CC $CFLAGS -c -o "$o" "../src/$f"
	OBJS="$OBJS $o"
done
for f in arch.c x86.c syscalls.c libc.c; do
	o=build/wasm_${f%.c}.o
	$CC $CFLAGS -Wall -c -o "$o" "$f"
	OBJS="$OBJS $o"
done

# memory: 16MB, of which the kernel manages the first 8MB (HIGH_MEMORY).
# Data starts at 0x5000, after the page directory and tables at 0.
$WASM_LD $LDFLAVOR --no-entry --no-stack-first --global-base=20480 -z stack-size=65536 \
	--initial-memory=16777216 --max-memory=16777216 \
	--export=__stack_pointer --export=__heap_base \
	-o linux.wasm $OBJS
ls -l linux.wasm
