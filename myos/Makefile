# ── 工具鏈(LLVM 路線,macOS 友善) ──
CC      := clang
LD      := ld.lld
# macOS 的 Homebrew llvm 是 keg-only:PATH 找不到 llvm-objcopy 時,自動去 brew 的路徑找
OBJCOPY := $(shell command -v llvm-objcopy 2>/dev/null || echo $$(brew --prefix llvm 2>/dev/null)/bin/llvm-objcopy)
TARGET  := --target=aarch64-elf
# GCC 路線改成:
#   CC := aarch64-elf-gcc ; LD := aarch64-elf-ld ; OBJCOPY := aarch64-elf-objcopy
#   並把 $(TARGET) 移除

# ── 編譯旗標 ──
# -ffreestanding：沒有標準函式庫環境
# -nostdlib     ：不連結標準函式庫
# -mgeneral-regs-only：先不用浮點/SIMD(中斷處理前不想煩惱它們)
CFLAGS  := $(TARGET) -ffreestanding -nostdlib -mgeneral-regs-only \
           -Wall -Wextra -O2 -Iinclude
LDFLAGS := -T linker.ld

# ── 來源檔 ──
SRCS_S  := arch/aarch64/boot.S arch/aarch64/vectors.S arch/aarch64/context.S
SRCS_C  := kernel/kmain.c kernel/kprintf.c kernel/console.c drivers/uart_pl011.c \
           kernel/page_alloc.c kernel/kmalloc.c \
           kernel/irq.c drivers/timer_arm.c kernel/sched.c kernel/semaphore.c \
           kernel/mmu.c kernel/syscall.c kernel/user.c \
           kernel/block.c drivers/ramdisk.c fs/fat32.c fs/vfs.c kernel/shell.c \
           drivers/mailbox.c drivers/fbcon.c drivers/font8x8.c
OBJS    := $(SRCS_S:.S=.o) $(SRCS_C:.c=.o) fat_img.o

all: kernel8.img

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# ── 模組 8:ramdisk 用的 FAT32 映像(需要 dosfstools + mtools)──
DISK_FILES := $(wildcard disk/*)
fat.img: $(DISK_FILES)
	rm -f $@
	dd if=/dev/zero of=$@ bs=1M count=4 2>/dev/null
	mkfs.fat -F 32 $@ >/dev/null 2>&1   # 4MB 對 FAT32 偏小,mkfs.fat 會警告,教學用無妨
	mcopy -i $@ $(DISK_FILES) ::/

# 把 fat.img 變成可連結的 .o(符號 _binary_fat_img_start/_end),資料放到 .ramdisk section
fat_img.o: fat.img
	$(OBJCOPY) -I binary -O elf64-littleaarch64 -B aarch64 \
		--rename-section .data=.ramdisk,alloc,load,readonly,data,contents $< $@

kernel8.elf: $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

kernel8.img: kernel8.elf
	$(OBJCOPY) -O binary $< $@

QEMU    := qemu-system-aarch64 -M raspi3b -display none -serial stdio
# 精準計時模式(模組 4 起的自動測試使用):用「執行的指令數」推進虛擬時間,
# 計時器中斷間隔分毫不差,但虛擬時間會跑得比真實時間快。
# (實測 macOS + QEMU 11:不加時計時器喚醒會延遲約 80ms,100Hz 只剩約 12Hz)
ICOUNT  := -icount shift=auto,sleep=off

# 跑 QEMU(序列埠導到終端機,Ctrl-C 結束)
run: kernel8.elf
	$(QEMU) -kernel $<

# 精準計時版的 run(tick 間隔精準,但會跑得比真實時間快)
run-icount: kernel8.elf
	$(QEMU) $(ICOUNT) -kernel $<

# 模組 10:開 QEMU 圖形視窗看 framebuffer(序列埠仍在終端機)
run-gui: kernel8.elf
	qemu-system-aarch64 -M raspi3b -serial stdio -kernel $<

# 跑 QEMU 並等除錯器(另開終端:lldb / gdb-multiarch 連 :1234)
debug: kernel8.elf
	$(QEMU) -kernel $< -S -s

# 自動驗證:跑 5 秒,比對 UART 輸出(腳本在教材 repo 的 tools/)
test: kernel8.elf
	QEMU_EXTRA='$(ICOUNT)' TIMEOUT=12 \
	INPUT='help\nls\ncat hello.txt\nmeminfo\nuptime\nps\necho a  b   c\nfoo\nechx\bo hi\n' \
	../tools/qemu-test.sh $< \
		'myos shell. type .help.' \
		'^  meminfo  - memory usage' \
		'HELLO.TXT  40 bytes' \
		'^Hello, this file lives on a FAT32 disk!' \
		'^free pages: [0-9]+ \([0-9]+ KB\)' \
		'^uptime: [1-9][0-9]* ticks' \
		'^  1    RUNNING  \(current\)' '^  2    READY' \
		'^a b c ' \
		'unknown command: foo' 'fbcon: back to UART' \
		'^hi '
	QEMU_EXTRA='$(ICOUNT)' ../tools/qemu-screendump.sh $< screen.ppm 4
	../tools/fb-check.py screen.ppm drivers/font8x8.c \
		'-4:scroll test line 100' \
		'-3:Hello, HDMI! rendered by MY framebuffer console.' \
		'-2:kprintf did not change at all.'

clean:
	rm -f $(OBJS) kernel8.elf kernel8.img fat.img screen.ppm

.PHONY: all run run-icount run-gui debug test clean
