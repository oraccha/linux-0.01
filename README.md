# Linux 0.01 on modern gcc + QEMU

Linus Torvalds' original Linux 0.01 (September 1991, from
`kernel.org/pub/linux/kernel/Historic/linux-0.01.tar.gz`), built with a current
gcc/binutils and booted in QEMU, up to a working shell on a Minix v1 root disk.

Unlike the existing ports (mariuz/isoux, all based on Abdel Benamrouche's 2008
"0.01-rm"), this keeps the kernel as close to the original as possible: a.out
executables, the original 0.01 system calls, no ELF loader, no added syscalls.
The first commit in git is the untouched 1991 tree; every change since is in
the history.

![bash 1.05 running on Linux 0.01 in QEMU](docs/bash-session.png)

## Quick start

Needs Docker (for the 32-bit x86 toolchain) and QEMU. Tested on macOS with
Apple Silicon; a Linux host with `qemu-system-i386` should work the same way.

```bash
brew install qemu          # host emulator (macOS; use your package manager elsewhere)
./build.sh                 # kernel + userland + disk images (needs Docker)
./run.sh                   # boot; the console is the QEMU window
./run-term.sh              # same, console drawn in this terminal (curses)
```

`run-term.sh` quits with Esc 2 (QEMU monitor), then `quit`. It also opens
`out/monitor.sock`, so another shell (or an agent) can type into the guest:
`python3 tools-modern/qtype.py 'ls -l /bin\n'`.

`build.sh` compiles in an `linux/amd64` Debian container (`gcc -m32`, binutils,
`bin86` for the 16-bit boot sector) and produces:

| file | contents |
|---|---|
| `out/floppy.img` | boot sector + kernel (`src/Image`), padded to 1.44MB |
| `out/hd.img` | IDE disk, 20 cyl × 16 heads × 63 sectors; partition 1 = Minix v1 root |

The disk geometry is compiled into the kernel (`QEMU_HD` in
`src/include/linux/config.h`) and pinned on the QEMU command line in `run.sh`;
0.01 does not probe it.

## What you get

```
Partition table ok.
9902/10048 free blocks
3341/3360 free inodes
1522 buffers = 1558528 bytes buffer space
 Ok.

bash# echo abc > /tmp/f; cat /tmp/f | cat
abc
bash# for i in 1 2 3; do echo n$i; done
```

`init/main.c` runs `/bin/update` and `/bin/sh` on `/dev/tty0`, as in 1991.

* `/bin/update` is the **original 1991 binary** from the 0.01 release
  (oldlinux.org mirror), executed unmodified by the rebuilt kernel.
* `/bin/sh` is **GNU bash 1.05** (1990, no job control), an unmodified
  period Linux binary. The 0.01 release shipped `bash.Z` (bash 1.08), but that
  file is on no surviving mirror. The oldest Linux bash binary left is the one
  on `rootimage-0.11-for-orig` (oldlinux.org), the root disk for the original,
  unmodified 0.11 bootimage. `build.sh` downloads that image and extracts
  `/bin/sh` with `tools-modern/minixget.py`. It runs on 0.01 unchanged:
  pipes, redirection, `for`, `&&`/`||`, line editing.
* `/bin/msh` is the small stand-in shell written for this port
  (`userland/sh.c`, builtins `cd exit sync help`). `ls cat echo mkdir rm sync`
  are likewise tiny programs over raw `int $0x80` syscalls, linked at address 0
  and wrapped into ZMAGIC a.out by `tools-modern/mkaout.py`.
* New directories come out `rw-r--r--`: that is 0.01's own `umask` of 0133
  in `INIT_TASK`, not a porting bug.

## What had to change in the kernel, and why

Build system
* `gas`/`gld`/`gar` → `as --32`/`ld -m elf_i386`/`ar`; CFLAGS
  `-m32 -std=gnu89 -fleading-underscore -fno-builtin -fno-stack-protector -fno-pic …`
  (`-fleading-underscore` keeps the a.out symbol names the assembly uses).
* The kernel is linked as ELF at 0 and flattened with `objcopy`; `tools/build.c`
  no longer strips a 1024-byte a.out header. `SYSSIZE` is computed with `stat`.
* `boot/boot.s` is assembled with bin86 `as86`; its Minix-style `|` comments
  are converted to `!` at build time (the source file is unchanged).

Assembler syntax (old gas → current gas)
* `.align n` → `.p2align n`; `*` on indirect `call`/`ljmp`;
  `xorl %al,%al` → `xorl %eax,%eax` (old gas sized by the suffix).

Inline asm semantics (where modern gcc is stricter or optimises harder)
* Inputs that also appear in the clobber list are rejected by modern gcc.
  `tools-modern/fixasm.py` rewrites them mechanically into dummy outputs tied
  to the inputs and renumbers `%N` (string.h, memory.h, console.c, hd.c, …).
* `io.h`, `system.h`, `segment.h` asm are made compiler barriers
  (`volatile` + `"memory"`): gcc 1.x never moved memory accesses across asm.
* Byte operands use `"q"`; `switch_to` declares `%ecx` as modified;
  `get_base` output is early-clobber.
* `std` without a following `cld` (get_free_page, memmove, scrdown, head.s):
  modern gcc emits its own `rep movs` (e.g. struct copy in `copy_process`)
  assuming DF=0, so DF is restored.
* `main.c` syscall stubs are `extern inline` + `always_inline`; `console.c`
  statics referenced by name from asm are marked `used`.

Running under QEMU
* `hd_init` selects the master drive first (SeaBIOS can leave the absent slave
  selected, whose status reads 0).
* The HD IRQ uses an interrupt gate instead of a trap gate (as 0.11 does): QEMU
  has the next sector ready instantly, so a nested IRQ re-entered `read_intr`
  and overwrote sector 0 — about 1 boot in 10 died with "Bad partition table".
* `add_request` runs with interrupts off (as in 0.11). If a request completed
  while `sorting` was set, `do_request` returned early but left `do_hd` set,
  so the queue was never restarted and the reader slept forever. With QEMU's
  instant disk this hung the 200 KB bash `execve` in some boots.
* Keyboard maps switched from Finnish to US (QEMU sends US-position scancodes);
  the original maps are kept in a comment in `kernel/keyboard.s`.
* `QEMU_HD` disk type added to `config.h` (original `LINUS_HD`/`LASU_HD` kept).

## Tools

* `tools-modern/fixasm.py` — inline-asm constraint rewriter (`--barrier` mode too)
* `tools-modern/mkminix.py` — MBR + Minix v1 filesystem builder, no mount needed
* `tools-modern/mkaout.py` — flat binary → 0.01 ZMAGIC a.out
* `tools-modern/minixget.py` — read-only Minix v1 lister/extractor
* `tools-modern/qshot.py` — headless boot, type keys, save a PNG of the screen
* `tools-modern/qtype.py` — type into a guest started by `run-term.sh`

```bash
python3 tools-modern/qshot.py out/shot.png 10 'ls -l /bin
' -- -m 16 -drive file=out/floppy.img,if=floppy,format=raw \
  -drive file=out/hd.img,if=none,id=hd0,format=raw \
  -device ide-hd,drive=hd0,bus=ide.0,cyls=20,heads=16,secs=63 -boot a
```

## Downloaded binaries

`build.sh` fetches two period binaries from the oldlinux.org archive, which is
now hosted on GitHub as
[oldlinux-web/oldlinux-files](https://github.com/oldlinux-web/oldlinux-files),
and checks their SHA-256 before use. They are not stored in
this repository.

| file | source | used for |
|---|---|---|
| `update.Z` | `Linux-0.01/binaries/sbin/update.Z` | `/bin/update` |
| `rootimage-0.11-for-orig` | `images/rootimage-0.11-for-orig` | `/bin/sh` (bash 1.05) |

bash is GNU software under the GPL. If you redistribute a built `out/hd.img`,
point to its source as well (`bin/old/bash/bash-1.05/` in the same archive).

## License

* `src/` — Linux 0.01, (C) 1991 Linus Torvalds, together with the porting
  changes made here. It stays under the original 0.01 terms from
  [RELNOTES-0.01](https://www.kernel.org/pub/linux/kernel/Historic/old-versions/RELNOTES-0.01):
  redistribution is allowed if the full source is freely available, the
  copyright notices are kept intact, and no fee is charged. (Linux moved to
  the GPL v2 with 0.12; that change does not apply to the 0.01 sources.)
* Everything else (build scripts, `tools-modern/`, `userland/`, docs) is under
  the [MIT No Attribution](LICENSE) license.

This port was developed with the help of Claude Code (an AI coding assistant);
commits carry a `Co-Authored-By` line to show where.
