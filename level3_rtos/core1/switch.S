.global switch_context

# void switch_context(uint64_t *old_sp, uint64_t new_sp);
# a0 points to old_sp (where we save the current stack pointer)
# a1 is the new_sp (the stack pointer we want to switch to)
switch_context:
    # 1. Save all callee-saved registers on the current stack
    # In C calling convention, we only need to save s0-s11, ra, and sp.
    # We adjust stack by 104 bytes (13 registers * 8 bytes)
    addi sp, sp, -104
    sd ra, 0(sp)
    sd s0, 8(sp)
    sd s1, 16(sp)
    sd s2, 24(sp)
    sd s3, 32(sp)
    sd s4, 40(sp)
    sd s5, 48(sp)
    sd s6, 56(sp)
    sd s7, 64(sp)
    sd s8, 72(sp)
    sd s9, 80(sp)
    sd s10, 88(sp)
    sd s11, 96(sp)

    # 2. Save current stack pointer to *old_sp
    sd sp, 0(a0)

    # 3. Switch stack pointer to new_sp
    mv sp, a1

    # 4. Restore registers from the new stack
    ld ra, 0(sp)
    ld s0, 8(sp)
    ld s1, 16(sp)
    ld s2, 24(sp)
    ld s3, 32(sp)
    ld s4, 40(sp)
    ld s5, 48(sp)
    ld s6, 56(sp)
    ld s7, 64(sp)
    ld s8, 72(sp)
    ld s9, 80(sp)
    ld s10, 88(sp)
    ld s11, 96(sp)
    addi sp, sp, 104

    # 5. Return to the restored ra (return address)
    ret
