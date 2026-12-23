#include <natives-dsl.h>

// so we dont conflict with the jdk/internal version
DECLARE_NATIVE_OVERLOADED("sun/misc", VM, initialize, "()V", 1) { return value_null(); }

// Same contract as HotSpot's JVM_GetNanoTimeAdjustment: how far the current time is from `offsetInSeconds`, in
// nanoseconds, or -1 when the offset is so far off (2^32 seconds) that the result might not fit. java.time.Clock adds
// this to an offset it caches, so a constant here would freeze Instant.now() and LocalDateTime.now()
DECLARE_NATIVE("jdk/internal/misc", VM, getNanoTimeAdjustment, "(J)J") {
  const s64 max_diff_secs = (s64)1 << 32;
  s64 offset_secs = args[0].l;
  s64 now_us = (s64)get_unix_us();
  s64 seconds = now_us / 1000000;
  // Compared without subtracting first: the offset comes from the caller and may be any long
  if (offset_secs >= seconds + max_diff_secs || offset_secs <= seconds - max_diff_secs)
    return (stack_value){.l = -1};
  return (stack_value){.l = (seconds - offset_secs) * 1000000000 + (now_us % 1000000) * 1000};
}

// The loader of the innermost frame that is not the JDK's, or nullptr. ObjectInputStream resolves classes with it
DECLARE_NATIVE("jdk/internal/misc", VM, latestUserDefinedLoader0, "()Ljava/lang/ClassLoader;") {
  for (stack_frame *frame = thread->stack.top; frame; frame = frame->prev) {
    classdesc *cd = frame->method->my_class;
    object loader = cd->is_app_class ? system_classloader(thread)->java_mirror : cd->classloader->java_mirror;
    if (loader)
      return (stack_value){.obj = loader};
  }
  return value_null();
}
