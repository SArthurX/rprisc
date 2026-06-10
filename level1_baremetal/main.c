#include <stdint.h>

// UART 0 address on QEMU RISC-V virt machine
#define UART0_BASE 0x10000000
#define UART0_THR  ((volatile uint8_t *)(UART0_BASE + 0))
#define UART0_LSR  ((volatile uint8_t *)(UART0_BASE + 5))

#define LSR_THRE 0x20

// CLINT address on QEMU RISC-V virt machine
#define CLINT_BASE 0x02000000
#define CLINT_MSIP(hart) ((volatile uint32_t *)(CLINT_BASE + 4 * (hart)))

// Avoid BSS races by placing these in the .data section
volatile uint32_t bss_cleared __attribute__((section(".data"))) = 0;
volatile uint32_t print_lock __attribute__((section(".data"))) = 0;

volatile uint32_t sync_flag = 0;

void uart_putc(char c) {
    // Wait for Transmit Holding Register Empty
    while ((*UART0_LSR & LSR_THRE) == 0);
    *UART0_THR = c;
}

void uart_puts(const char *s) {
    while (*s) {
        if (*s == '\n') {
            uart_putc('\r');
        }
        uart_putc(*s++);
    }
}

void lock_print(void) {
    while (__sync_lock_test_and_set(&print_lock, 1));
}

void unlock_print(void) {
    __sync_lock_release(&print_lock);
}

void main_core0(void) {
    // 1. Signal that BSS clearing is complete, waking up Core 1
    bss_cleared = 1;

    // 2. Output boot message
    lock_print();
    uart_puts("[Core 0] Booted successfully!\n");
    uart_puts("[Core 0] Sending Software Interrupt (IPI) to Core 1...\n");
    unlock_print();
    
    // Set the sync flag
    sync_flag = 1;
    
    // Trigger Software Interrupt on Hart 1 (Core 1)
    *CLINT_MSIP(1) = 1;

    // Loop forever doing nothing
    while (1) {
        // Core 0 loop
    }
}

void main_core1(void) {
    lock_print();
    uart_puts("[Core 1] Booted, entering low power state (WFI), waiting for IPI...\n");
    unlock_print();
    
    while (1) {
        // Wait for interrupt
        __asm__ volatile("wfi");
    }
}

// Interrupt/Trap handler called from start.S
void c_trap_handler(uint64_t mcause, uint64_t mepc) {
    (void)mepc; // Unused parameter
    
    // Check if it's a Machine Software Interrupt (mcause MSB is 1, and code is 3)
    uint64_t is_interrupt = mcause & (1ULL << 63);
    uint64_t code = mcause & 0xff;
    
    if (is_interrupt && code == 3) {
        lock_print();
        uart_puts("[Core 1 Interrupt] Received IPI from Core 0!\n");
        uart_puts("[Core 1 Interrupt] Clearing IPI...\n");
        unlock_print();
        
        // Clear the MSIP register for Hart 1 to clear the interrupt pending bit
        *CLINT_MSIP(1) = 0;
    } else {
        lock_print();
        uart_puts("[Core 1 Interrupt] Unexpected trap received!\n");
        unlock_print();
    }
}
