#include <arrays.h>
#include <natives-dsl.h>

extern char **environ;

// Entries without a '=' are left out as in the JDK, and so is the variable the launcher passes the VM its own jar in
static const char *env_separator(const char *entry) {
  const char *eq = strchr(entry, '=');
  return eq && strncmp(entry, "BOOT_CLASSPATH=", strlen("BOOT_CLASSPATH=")) != 0 ? eq : nullptr;
}

// name0, value0, name1, value1, ... as the bytes the process was given
DECLARE_NATIVE("java/lang", ProcessEnvironment, environ, "()[[B") {
  int count = 0;
  for (char **e = environ; e && *e; ++e)
    count += env_separator(*e) != nullptr;
  handle *array =
      make_handle(thread, CreateObjectArray1D(thread, bootstrap_lookup_class(thread, STR("[B")), count * 2));
  int i = 0;
  for (char **e = environ; array->obj && e && *e; ++e) {
    const char *eq = env_separator(*e);
    if (!eq)
      continue;
    object name = CreateByteArray(thread, (u8 *)*e, (int)(eq - *e));
    if (!name)
      goto fail;
    ReferenceArrayStore(array->obj, i++, name);
    object value = CreateByteArray(thread, (u8 *)eq + 1, (int)strlen(eq + 1));
    if (!value)
      goto fail;
    ReferenceArrayStore(array->obj, i++, value);
  }
  object result = array->obj;
  drop_handle(thread, array);
  return (stack_value){.obj = result};

fail:
  drop_handle(thread, array);
  return value_null();
}

DECLARE_NATIVE("java/lang", ProcessImpl, init, "()V") { return value_null(); }

// private native int forkAndExec(int mode, byte[] helperpath,
// byte[] prog,
// byte[] argBlock, int argc,
// byte[] envBlock, int envc,
// byte[] dir,
// int[] fds,
// boolean redirectErrorStream)
DECLARE_NATIVE("java/lang", ProcessImpl, forkAndExec, "(I[B[B[BI[BI[B[IZ)I") {
  // Spawning processes is not supported; pretend the fork failed without noisily warning
  return (stack_value){.i = 0};
}

DECLARE_NATIVE("java/lang", ProcessHandleImpl, initNative, "()V") { return value_null(); }

DECLARE_NATIVE("java/lang", ProcessHandleImpl, getCurrentPid0, "()J") { return (stack_value){.l = 1}; }

DECLARE_NATIVE("java/lang", ProcessHandleImpl, isAlive0, "(J)J") { return (stack_value){.i = 0}; }

DECLARE_NATIVE("java/lang", ProcessHandleImpl, destroy0, "(JJZ)Z") { return (stack_value){.i = 1}; }

DECLARE_NATIVE("java/lang", ProcessHandleImpl, waitForProcessExit0, "(JZ)I") { return (stack_value){.i = 0}; }
