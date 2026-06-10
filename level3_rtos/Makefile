QEMU = qemu-system-riscv64
QEMU_FLAGS = -M virt -smp 2 -nographic -bios none \
             -device loader,file=core0/core0.elf \
             -device loader,file=core1/core1.elf

all:
	$(MAKE) -C core0
	$(MAKE) -C core1

run: all
	$(QEMU) $(QEMU_FLAGS)

clean:
	$(MAKE) -C core0 clean
	$(MAKE) -C core1 clean
