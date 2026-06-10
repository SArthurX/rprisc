.section .init
.global _start

_start:
    # Disable interrupts for now
    csrw mstatus, zero
    csrw mie, zero

    # Set up stack for Core 1
    la sp, stack1_end

    # Clear BSS for Core 1 (since it's a separate binary, it has its own BSS)
    la t0, _bss_start
    la t1, _bss_end
clear_bss:
    bge t0, t1, jump_core1
    sd zero, 0(t0)
    addi t0, t0, 8
    j clear_bss

jump_core1:
    tail main_core1
