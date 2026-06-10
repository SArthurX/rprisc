CC = riscv64-unknown-elf-gcc
LD = riscv64-unknown-elf-ld
OBJCOPY = riscv64-unknown-elf-objcopy

CFLAGS = -Wall -Wextra -O2 -ffreestanding -nostdlib -mcmodel=medany -g
LDFLAGS = -T link.ld -nostdlib

OBJS = start.o main.o

all: kernel.elf

kernel.elf: start.o main.o link.ld
	$(CC) $(CFLAGS) $(OBJS) -T link.ld -o kernel.elf

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

run: kernel.elf
	qemu-system-riscv64 -M virt -smp 2 -nographic -bios none -kernel kernel.elf
# smp = # cores
# nographic = no GUI
# bios none = no BIOS

clean:
	rm -f *.o kernel.elf
