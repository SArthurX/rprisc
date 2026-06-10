#include <stdint.h>

// UART 0 register definitions
#define UART0_BASE 0x10000000
#define UART0_THR  ((volatile uint8_t *)(UART0_BASE + 0))
#define UART0_LSR  ((volatile uint8_t *)(UART0_BASE + 5))
#define LSR_THRE   0x20

// Avoid BSS races by placing these in the .data section
volatile uint32_t bss_cleared __attribute__((section(".data"))) = 0;
volatile uint32_t print_lock __attribute__((section(".data"))) = 0;
volatile uint32_t ring_initialized __attribute__((section(".data"))) = 0;

// UART output helper with LSR check
void uart_putc(char c) {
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

// Spinlock for printing to prevent console scrambling
void lock_print(void) {
    while (__sync_lock_test_and_set(&print_lock, 1));
}

void unlock_print(void) {
    __sync_lock_release(&print_lock);
}

// ----------------------------------------------------
// Lockless SPSC Ring Buffer Design
// ----------------------------------------------------
#define BUFFER_SIZE 8 // Small size to demonstrate "buffer full" condition easily

struct ring_buffer {
    char data[BUFFER_SIZE];
    volatile uint32_t head; // Written by Producer (Core 0), read by Consumer (Core 1)
    volatile uint32_t tail; // Written by Consumer (Core 1), read by Producer (Core 0)
};

// Map the ring buffer to a specific shared memory address (0x80100000)
#define SHARED_MEM_BASE 0x80100000
volatile struct ring_buffer *const ring = (volatile struct ring_buffer *)SHARED_MEM_BASE;

// Simple delay function
void delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count; i++);
}

void main_core0(void) {
    // 1. Initialize Ring Buffer pointers
    ring->head = 0;
    ring->tail = 0;
    
    // Memory barrier to make sure writes are completed
    __sync_synchronize();

    // Signal Core 1 that BSS is cleared and ring buffer is initialized
    bss_cleared = 1;
    ring_initialized = 1;

    lock_print();
    uart_puts("[Core 0] Shared Ring Buffer initialized at 0x80100000.\n");
    unlock_print();

    char send_char = 'A';

    while (1) {
        // Check if ring buffer is full: (head + 1) % BUFFER_SIZE == tail
        uint32_t next_head = (ring->head + 1) % BUFFER_SIZE;
        
        while (next_head == ring->tail) {
            // Buffer is full! Output warning and wait.
            lock_print();
            uart_puts("[Core 0] Buffer FULL! Waiting for Core 1 to read...\n");
            unlock_print();
            delay(1000000); // Wait a bit to avoid flooding the console
        }

        // Push character to buffer
        ring->data[ring->head] = send_char;
        
        // Memory barrier: ensure the byte is written before head is updated
        __sync_synchronize();
        
        ring->head = next_head;

        lock_print();
        uart_putc('[');
        uart_puts("Core 0] Pushed: ");
        uart_putc(send_char);
        uart_putc('\n');
        unlock_print();

        // Increment character 'A' -> 'Z' -> 'A'
        send_char++;
        if (send_char > 'Z') {
            send_char = 'A';
        }

        // Delay to slow down Core 0 production rate
        delay(2000000);
    }
}

void main_core1(void) {
    // Wait until Core 0 initializes the ring buffer
    while (!ring_initialized);

    lock_print();
    uart_puts("[Core 1] Ready to read from Shared Ring Buffer.\n");
    unlock_print();

    while (1) {
        // Check if ring buffer is empty: head == tail
        while (ring->head == ring->tail) {
            // Buffer is empty, do a busy poll
            // In a real system, we might sleep here or wait for an interrupt
        }

        // Pop character from buffer
        char recv_char = ring->data[ring->tail];

        // Memory barrier: ensure the byte is read before tail is updated
        __sync_synchronize();

        ring->tail = (ring->tail + 1) % BUFFER_SIZE;

        lock_print();
        uart_putc('[');
        uart_puts("Core 1] Popped: ");
        uart_putc(recv_char);
        uart_putc('\n');
        unlock_print();

        // Core 1 reads slightly slower than Core 0 to trigger "buffer full" condition
        delay(4000000);
    }
}
