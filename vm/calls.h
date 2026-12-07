#include "vector.h"

DynamicStack call_stack;

static inline void call_push(int item) {
    push(&call_stack, item);
}

static inline int ret_pop() {
    return pop(&call_stack);
}