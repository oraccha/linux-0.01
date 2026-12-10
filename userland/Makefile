# Minimal userland for Linux 0.01, built with a modern gcc and wrapped as
# ZMAGIC a.out by ../tools-modern/mkaout.py
CC	=gcc
CFLAGS	=-m32 -march=i386 -Os -ffreestanding -fno-builtin -fno-pic -fno-pie \
	 -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -Wall
LDFLAGS	=-m elf_i386 -N -T user.ld -nostdlib
PROGS	=sh ls cat echo mkdir rm sync

all: $(addprefix bin/,$(PROGS))

%.o: %.c lib.h
	$(CC) $(CFLAGS) -c -o $@ $<

crt0.o: crt0.S
	$(CC) -m32 -c -o $@ $<

bin/%: crt0.o %.o lib.o
	@mkdir -p bin
	ld $(LDFLAGS) -o $*.elf crt0.o $*.o lib.o
	objcopy -O binary $*.elf $*.flat
	python3 ../tools-modern/mkaout.py $*.flat \
		$$(nm $*.elf | awk '$$3=="_start"{print $$1}') \
		$$(nm $*.elf | awk '$$3=="_end"{print $$1}') $@

.PRECIOUS: %.o

clean:
	rm -f *.o *.elf *.flat bin/*
