#include "scheduler.h"

tcb_t tasks[MAX_TASKS];
int num_tasks = 0;
int current_task = -1;

extern void switch_context(uint64_t *old_sp, uint64_t new_sp);

void scheduler_init(void) {
    num_tasks = 0;
    current_task = -1;
    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].active = 0;
    }
}

// Prepare the initial stack of a task so it looks like it was suspended by switch_context
int task_create(task_func_t func) {
    if (num_tasks >= MAX_TASKS) {
        return -1;
    }
    
    int id = num_tasks++;
    tcb_t *t = &tasks[id];
    t->func = func;
    t->active = 1;

    // Stack grows downwards, so start at the end of the stack array
    uint64_t *stack_top = &t->stack[STACK_SIZE];
    
    // Adjust by 13 words (13 registers * 8 bytes = 104 bytes saved in switch_context)
    stack_top -= 13;
    
    // Set ra (return address) to the task entry function
    stack_top[0] = (uint64_t)func; // ra is at offset 0
    
    // Set s0-s11 to 0 for debugging
    for (int i = 1; i <= 12; i++) {
        stack_top[i] = 0;
    }

    t->sp = (uint64_t)stack_top;
    return id;
}

void task_yield(void) {
    if (num_tasks <= 1) return;

    int old_task = current_task;
    int next_task = (current_task + 1) % num_tasks;
    current_task = next_task;

    // Switch context from old task to new task
    switch_context(&tasks[old_task].sp, tasks[next_task].sp);
}

void scheduler_start(void) {
    if (num_tasks == 0) {
        return;
    }
    
    current_task = 0;
    
    // Switch from the main startup thread to Task 0
    uint64_t dummy_sp;
    switch_context(&dummy_sp, tasks[0].sp);
}
