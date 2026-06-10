CC = riscv64-unknown-elf-gcc
LD = riscv64-unknown-elf-ld
OBJCOPY = riscv64-unknown-elf-objcopy

CFLAGS = -Wall -Wextra -O2 -ffreestanding -nostdlib -mcmodel=medany -g
LDFLAGS = -T link.ld -nostdlib

OBJS = start.o main.o scheduler.o switch.o

all: core1.elf

core1.elf: $(OBJS) link.ld
	$(CC) $(CFLAGS) $(OBJS) -T link.ld -o core1.elf

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o core1.elf
