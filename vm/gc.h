#ifndef GC_H
#define GC_H

#include <bjvm.h>

int in_heap(const vm *vm, object field);
void major_gc(vm *vm);
// Hand the unused part of the heap back to the OS. Callers must not hold pointers past heap_used.
void release_unused_heap(vm *vm);
size_t size_of_object(obj_header *obj);

#endif