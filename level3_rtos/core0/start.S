.section .init
.global _start

_start:
    # Disable interrupts during boot
    csrw mstatus, zero
    csrw mie, zero

    # Read hart ID (CPU ID)
    csrr a0, mhartid
    li t0, 0
    beq a0, t0, boot_core0
    
    # If Core 1 (Hart 1), jump directly to the start of Core 1's memory space
    # Core 1's program is compiled to run at 0x80200000.
    li t0, 0x80200000
    jr t0

boot_core0:
    # Set up stack for Core 0
    la sp, stack0_end
    
    # Clear BSS
    la t0, _bss_start
    la t1, _bss_end
clear_bss:
    bge t0, t1, jump_core0
    sd zero, 0(t0)
    addi t0, t0, 8
    j clear_bss

jump_core0:
    tail main_core0
