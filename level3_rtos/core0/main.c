#include <stdint.h>

#define UART0_BASE 0x10000000
#define UART0_THR  ((volatile uint8_t *)(UART0_BASE + 0))
#define UART0_LSR  ((volatile uint8_t *)(UART0_BASE + 5))
#define LSR_THRE   0x20

struct ring_buffer {
    char data[8];
    volatile uint32_t head;
    volatile uint32_t tail;
};

// We define a shared memory layout so both cores reference the same fields 
// at the same physical offset.
struct shared_layout {
    volatile uint32_t print_lock;
    volatile uint32_t ring_initialized;
    struct ring_buffer ring;
};

#define SHARED_MEM_BASE 0x80100000
volatile struct shared_layout *const shared = (volatile struct shared_layout *)SHARED_MEM_BASE;

// Variable used in start.S to coordinate Core 1's boot trampoline
volatile uint32_t bss_cleared __attribute__((section(".data"))) = 0;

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

void lock_print(void) {
    while (__sync_lock_test_and_set(&shared->print_lock, 1));
}

void unlock_print(void) {
    __sync_lock_release(&shared->print_lock);
}

void delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count; i++);
}

void main_core0(void) {
    // Initialize shared lock and ring buffer pointers
    shared->print_lock = 0;
    shared->ring.head = 0;
    shared->ring.tail = 0;
    __sync_synchronize();

    // Signal Core 1 (Hart 1) to jump to its binary (it was busy waiting on bss_cleared in start.S)
    bss_cleared = 1;
    
    // Signal that shared ring is initialized
    shared->ring_initialized = 1;

    lock_print();
    uart_puts("[Core 0] Standalone binary booted. Shared layout initialized.\n");
    unlock_print();

    char send_char = 'A';
    while (1) {
        uint32_t next_head = (shared->ring.head + 1) % 8;

        while (next_head == shared->ring.tail) {
            // Buffer is full, wait for Core 1 tasks to read
            lock_print();
            uart_puts("[Core 0] Buffer FULL. Waiting for Core 1 task...\n");
            unlock_print();
            delay(1000000);
        }

        shared->ring.data[shared->ring.head] = send_char;
        __sync_synchronize();
        shared->ring.head = next_head;

        lock_print();
        uart_puts("[Core 0] Pushed: ");
        uart_putc(send_char);
        uart_puts("\n");
        unlock_print();

        send_char++;
        if (send_char > 'Z') {
            send_char = 'A';
        }

        delay(3000000);
    }
}
