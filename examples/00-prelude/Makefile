# 模組 0 範例:最小裸機 Hello(LLVM 路線)
CC      := clang --target=aarch64-elf
LD      := ld.lld
CFLAGS  := -ffreestanding -nostdlib -O0

all: kernel8.elf

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

kernel8.elf: boot.o kmain.o linker.ld
	$(LD) -T linker.ld boot.o kmain.o -o $@

run: kernel8.elf
	qemu-system-aarch64 -M raspi3b -display none -serial stdio -kernel $<

test: kernel8.elf
	../../tools/qemu-test.sh $< 'Hello from bare metal!'

clean:
	rm -f *.o *.elf *.s

.PHONY: all run test clean
