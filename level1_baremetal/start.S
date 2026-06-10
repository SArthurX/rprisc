.section .init
.global _start

_start:
    # Disable interrupts globally during boot
    csrw mstatus, zero
    csrw mie, zero

    # Read hart ID (CPU ID) first
    csrr a0, mhartid

    # addi t0, x0, 0 => same function. li is more readable。
    # x0 is Ground register so it always returns 0
    # so it will set t0 to be 0.
    li t0, 0 

    # if a0 equals to t0, then jump to _core0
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
    
    # Set up trap vector (mtvec)
    la t0, trap_vector
    csrw mtvec, t0
    
    # Enable Machine Software Interrupt (MSI) in mie (bit 3)
    li t0, 8  # 1 << 3
    csrs mie, t0
    
    # Enable global interrupts in mstatus (MIE bit, bit 3)
    li t0, 8  # 1 << 3
    csrs mstatus, t0

    tail main_core1

.align 4
trap_vector:
    # Simple trap handler
    # Save caller-saved registers
    addi sp, sp, -128
    sd ra, 0(sp)
    sd t0, 8(sp)
    sd t1, 16(sp)
    sd t2, 24(sp)
    sd a0, 32(sp)
    sd a1, 40(sp)
    sd a2, 48(sp)
    sd a3, 56(sp)
    sd a4, 64(sp)
    sd a5, 72(sp)
    
    # Call C trap handler
    csrr a0, mcause
    csrr a1, mepc
    call c_trap_handler
    
    # Restore caller-saved registers
    ld ra, 0(sp)
    ld t0, 8(sp)
    ld t1, 16(sp)
    ld t2, 24(sp)
    ld a0, 32(sp)
    ld a1, 40(sp)
    ld a2, 48(sp)
    ld a3, 56(sp)
    ld a4, 64(sp)
    ld a5, 72(sp)
    addi sp, sp, 128
    mret
