#include <natives-dsl.h>

DECLARE_NATIVE("java/io", ObjectStreamClass, initNative, "()V") { return value_null(); }

// Part of the default serialVersionUID, so it must say what HotSpot says: whether the class itself has a <clinit>
DECLARE_NATIVE("java/io", ObjectStreamClass, hasStaticInitializer, "(Ljava/lang/Class;)Z") {
  classdesc *desc = unmirror_class(args[0].handle->obj);
  for (int i = 0; i < desc->methods_count; ++i)
    if (desc->methods[i].is_clinit)
      return (stack_value){.i = 1};
  return (stack_value){.i = 0};
}
