#include "scheduler.h"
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

// Must match Core 0's definition exactly in memory offset
struct shared_layout {
    volatile uint32_t print_lock;
    volatile uint32_t ring_initialized;
    struct ring_buffer ring;
};

#define SHARED_MEM_BASE 0x80100000
volatile struct shared_layout *const shared = (volatile struct shared_layout *)SHARED_MEM_BASE;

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

// ----------------------------------------------------
// RTOS Task 1: Read from Shared Ring Buffer
// ----------------------------------------------------
void task1_read_shared_mem(void) {
    lock_print();
    uart_puts("[Core 1 Task 1] Running. Waiting for Ring Buffer init...\n");
    unlock_print();

    while (!shared->ring_initialized) {
        task_yield();
    }

    lock_print();
    uart_puts("[Core 1 Task 1] Shared Ring Buffer detected. Starting loop...\n");
    unlock_print();

    while (1) {
        // If ring buffer is empty, yield to let other tasks run
        while (shared->ring.head == shared->ring.tail) {
            task_yield();
        }

        // Pop character
        char recv_char = shared->ring.data[shared->ring.tail];
        __sync_synchronize();
        shared->ring.tail = (shared->ring.tail + 1) % 8;

        lock_print();
        uart_puts("[Core 1 Task 1] Popped: ");
        uart_putc(recv_char);
        uart_puts("\n");
        unlock_print();

        task_yield();
    }
}

// ----------------------------------------------------
// RTOS Task 2: Background Heartbeat Status Printer
// ----------------------------------------------------
void task2_heartbeat(void) {
    int count = 0;
    while (1) {
        lock_print();
        uart_puts("[Core 1 Task 2] Heartbeat tick: ");
        uart_putc('0' + (count % 10));
        uart_puts("\n");
        unlock_print();

        count++;
        
        // Let Task 1 check the queue
        task_yield();

        // Delay to make it periodic
        delay(4000000);
    }
}

void main_core1(void) {
    // Wait until Core 0 initializes the shared memory area
    // (This guarantees shared->print_lock is initialized to 0)
    delay(1000000);

    lock_print();
    uart_puts("[Core 1] Booted separate binary. Initializing cooperative scheduler...\n");
    unlock_print();

    scheduler_init();
    task_create(task1_read_shared_mem);
    task_create(task2_heartbeat);

    lock_print();
    uart_puts("[Core 1] Starting scheduler (entering Task 1)...\n");
    unlock_print();

    scheduler_start();

    // Should never reach here
    while (1);
}
