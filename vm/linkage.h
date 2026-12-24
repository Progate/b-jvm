#ifndef LINKAGE_H
#define LINKAGE_H

#include <bjvm.h>

int link_class(vm_thread *thread, classdesc *classdesc);

// Set on the methods of a linked class that have not been analyzed yet. Larger than any thread stack, and small enough
// that adding it to a frame address does not wrap on wasm32
#define FRAME_SIZE_NOT_ANALYZED (1u << 26)
// Analyze a method before its first frame is pushed. Returns nonzero and raises VerifyError if its code is invalid
int prepare_method_code(vm_thread *thread, cp_method *method);
void setup_super_hierarchy(classdesc *classdesc);

#endif