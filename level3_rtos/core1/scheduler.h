#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

#define MAX_TASKS 4
#define STACK_SIZE 1024

typedef void (*task_func_t)(void);

// Task Control Block
typedef struct {
    uint64_t sp;               // Current stack pointer of the task
    task_func_t func;          // Task entry function
    uint64_t stack[STACK_SIZE]; // Stack space
    int active;
} tcb_t;

void scheduler_init(void);
int task_create(task_func_t func);
void task_yield(void);
void scheduler_start(void);

#endif
