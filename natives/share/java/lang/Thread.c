#include <monitors.h>
#include <natives-dsl.h>
#include <roundrobin_scheduler.h>

DECLARE_NATIVE("java/lang", Thread, registerNatives, "()V") { return value_null(); }

DECLARE_NATIVE("java/lang", Thread, currentThread, "()Ljava/lang/Thread;") {
  return (stack_value){.obj = (void *)thread->thread_obj};
}

DECLARE_NATIVE("java/lang", Thread, setPriority0, "(I)V") { return value_null(); }

DECLARE_NATIVE("java/lang", Thread, holdsLock, "(Ljava/lang/Object;)Z") {
  assert(argc == 1);
  handle *lock_obj = args[0].handle;
  if (!lock_obj) {
    raise_null_pointer_exception(thread);
    return value_null();
  }

  u32 hold_count = current_thread_hold_count(thread, lock_obj->obj);
  return (stack_value){.i = hold_count > 0};
}

DECLARE_NATIVE("java/lang", Thread, start0, "()V") {
  rr_scheduler *scheduler = thread->vm->scheduler;
  if (!scheduler)
    return value_null(); // TODO throw error instead

#define this_thread ((struct native_Thread *)obj->obj)
  vm_thread *wrapped_thread = create_vm_thread(thread->vm, thread, this_thread, default_thread_options());

  cp_method *run = method_lookup(obj->obj->descriptor, STR("run"), STR("()V"), true, true);
  stack_value argz[1] = {{.obj = obj->obj}};

  wrapped_thread->started_by_java = true;
  this_thread->eetop = (intptr_t)wrapped_thread;
  rr_scheduler_run(scheduler, (call_interpreter_t){{wrapped_thread, run, argz}});
#undef this_thread

  return value_null();
}

DECLARE_NATIVE("java/lang", Thread, ensureMaterializedForStackWalk, "(Ljava/lang/Object;)V") { return value_null(); }

DECLARE_NATIVE("java/lang", Thread, getNextThreadIdOffset, "()J") {
  return (stack_value){.l = (intptr_t)&thread->vm->next_thread_id};
}

DECLARE_NATIVE("java/lang", Thread, currentCarrierThread, "()Ljava/lang/Thread;") {
  return (stack_value){.obj = (void *)thread->carrier_obj};
}

DECLARE_NATIVE("java/lang", Thread, interrupt0, "()V") {
  StoreFieldBoolean(obj->obj, "interrupted", true);

  [[maybe_unused]] rr_scheduler *scheduler = thread->vm->scheduler;
  // todo: inform scheduler of interrupt, cause thread to potentially awake if yielded
  // todo: maybe also only do this if previously wasn't interrupted already?

  return value_null();
}

DECLARE_ASYNC_NATIVE("java/lang", Thread, sleepNanos0, "(J)V", locals(rr_wakeup_info wakeup_info), invoked_methods()) {

  DEBUG_PEDANTIC_YIELD(self->wakeup_info);

  assert(argc == 1);
  s64 nanos = args[0].l;
  assert(nanos >= 0); // this is always checked before calling this private method

  if (thread->thread_obj->interrupted) {
    thread->thread_obj->interrupted = false; // throw and reset flag
    raise_vm_exception(thread, STR("java/lang/InterruptedException"), STR("Thread interrupted before sleeping"));
    ASYNC_RETURN_VOID();
  }

  u64 start_us = get_unix_us(), sleep_us = (u64)nanos / 1000, end;
  if (__builtin_add_overflow(start_us, sleep_us, &end)) {
    end = 0; // overflow, just sleep forever
  }

  self->wakeup_info.kind = RR_WAKEUP_SLEEP;
  self->wakeup_info.wakeup_us = end;
  ASYNC_YIELD((void *)&self->wakeup_info);

  DEBUG_PEDANTIC_YIELD(self->wakeup_info);

  // re-check interrupt status after wakeup
  if (thread->thread_obj->interrupted) {
    thread->thread_obj->interrupted = false; // throw and reset flag
    raise_vm_exception(thread, STR("java/lang/InterruptedException"), STR("Thread interrupted while sleeping"));
    ASYNC_RETURN_VOID();
  }

  ASYNC_END_VOID();
}

DECLARE_NATIVE("java/lang", Thread, clearInterruptEvent, "()V") {
  return value_null(); // openjdk only does something here on Windows devices
}

DECLARE_NATIVE("java/lang", Thread, setNativeName, "(Ljava/lang/String;)V") { return value_null(); }

DECLARE_ASYNC_NATIVE("java/lang", Thread, yield0, "()V", locals(rr_wakeup_info wakeup_info), invoked_methods()) {
  // Thread.yield has no synchronization semantics (JLS 17.9);
  // the JVM is free to implement it as a no-op or treat it as a scheduling hint.
  // This is usually used to "encourage" more context switches to improve throughput, but
  // "It is rarely appropriate to use this method" (OpenJDK).

  self->wakeup_info.kind = RR_WAKEUP_YIELDING;
  ASYNC_YIELD((void *)&self->wakeup_info);

  DEBUG_PEDANTIC_YIELD(self->wakeup_info);

  ASYNC_END_VOID();
}

// レシーバのキャリア VM スレッドが現在動かしている Thread を差し替える。
// 仮想スレッドの mount/unmount で、実行中の Thread.currentThread() の見え方を変える
DECLARE_NATIVE("java/lang", Thread, setCurrentThread, "(Ljava/lang/Thread;)V") {
  for (int i = 0; i < arrlen(thread->vm->active_threads); ++i) {
    vm_thread *carrier = thread->vm->active_threads[i];
    if ((obj_header *)carrier->carrier_obj == obj->obj) {
      carrier->thread_obj = (struct native_Thread *)args[0].handle->obj;
      return value_null();
    }
  }
  return value_null();
}

// ScopedValue の検索は Thread の scopedValueBindings フィールドから始まる
DECLARE_NATIVE("java/lang", Thread, findScopedValueBindings, "()Ljava/lang/Object;") {
  return (stack_value){
      .obj = thread->thread_obj ? (void *)thread->thread_obj->scopedValueBindings : nullptr};
}

// ScopedValue のルックアップキャッシュ。Java 側のフィールドではなく VM スレッドが保持する
DECLARE_NATIVE("java/lang", Thread, scopedValueCache, "()[Ljava/lang/Object;") {
  return (stack_value){.obj = (void *)thread->scoped_value_cache};
}

DECLARE_NATIVE("java/lang", Thread, setScopedValueCache, "([Ljava/lang/Object;)V") {
  thread->scoped_value_cache = args[0].handle->obj;
  return value_null();
}

// 生きているプラットフォームスレッドの一覧（Thread.getAllStackTraces 等が使う）
DECLARE_NATIVE("java/lang", Thread, getThreads, "()[Ljava/lang/Thread;") {
  vm *vm = thread->vm;
  obj_header *arr = CreateObjectArray1D(thread, cached_classes(vm)->thread, arrlen(vm->active_threads));
  if (!arr) {
    return value_null();
  }
  int j = 0;
  for (int i = 0; i < arrlen(vm->active_threads); ++i) {
    object tobj = (object)vm->active_threads[i]->thread_obj;
    if (tobj) {
      *((void **)ArrayData(arr) + j++) = tobj;
    }
  }
  return (stack_value){.obj = arr};
}

// 各スレッドの現在位置から StackTraceElement[] を組み立てる。
// 他スレッドはスケジューラに譲った点で止まっているのでフレームはそのまま読める
DECLARE_NATIVE("java/lang", Thread, dumpThreads, "([Ljava/lang/Thread;)[[Ljava/lang/StackTraceElement;") {
  vm *vm = thread->vm;
  classdesc *ste = cached_classes(vm)->stack_trace_element;
  classdesc *ste_arr = get_or_create_array_classdesc(thread, ste);
  int n = args[0].handle->obj ? ArrayLength(args[0].handle->obj) : 0;
  obj_header *outer = CreateObjectArray1D(thread, ste_arr, n);
  if (!outer) {
    return value_null();
  }
  for (int i = 0; i < n; ++i) {
    object tobj = *((object *)ArrayData(args[0].handle->obj) + i);
    vm_thread *target = nullptr;
    for (int k = 0; k < arrlen(vm->active_threads); ++k) {
      if ((object)vm->active_threads[k]->thread_obj == tobj) {
        target = vm->active_threads[k];
        break;
      }
    }
    object trace = target ? build_stack_trace(thread, target->stack.top, count_frames(target->stack.top))
                          : CreateObjectArray1D(thread, ste, 0);
    *((void **)ArrayData(outer) + i) = trace;
  }
  return (stack_value){.obj = outer};
}
