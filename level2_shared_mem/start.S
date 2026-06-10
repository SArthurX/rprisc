.section .init
.global _start

_start:
    # Disable interrupts globally during boot
    csrw mstatus, zero
    csrw mie, zero

    # Read hart ID (CPU ID)
    csrr a0, mhartid
    li t0, 0
    beq a0, t0, boot_core0

    # For Core 1 (and others), wait until Core 0 sets bss_cleared
wait_for_bss:
    la t0, bss_cleared
    lw t1, 0(t0)
    beqz t1, wait_for_bss

    li t0, 1
    beq a0, t0, boot_core1

park_other_cores:
    # If there are other cores, just park them in infinite sleep
    wfi
    j park_other_cores

boot_core0:
    # Set up stack for Core 0
    la sp, stack0_end
    
    # Clear BSS (only Core 0 does this)
    la t0, _bss_start
    la t1, _bss_end
clear_bss:
    bge t0, t1, jump_core0
    sd zero, 0(t0)
    addi t0, t0, 8
    j clear_bss

jump_core0:
    tail main_core0

boot_core1:
    # Set up stack for Core 1
    la sp, stack1_end
    
    # In Level 2, we are using pure lockless polling on shared memory,
    # so we do not need to enable interrupts here.
    tail main_core1
