#include <errno.h>
#include <natives-dsl.h>
#ifdef EMSCRIPTEN
#include <fcntl.h>
#else
#include <sys/fcntl.h>
#endif
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

DECLARE_NATIVE("java/io", FileInputStream, initIDs, "()V") { return value_null(); }

DECLARE_NATIVE("java/io", FileInputStream, open0, "(Ljava/lang/String;)V") {
  if (!args[0].handle->obj)
    return value_null();

  heap_string filename = AsHeapString(args[0].handle->obj, on_oom);

  // this method does no allocations or yielding, so we can use the same pointer
  obj_header *fd = LoadFieldObject(obj->obj, "java/io/FileDescriptor", "fd");
  DCHECK(fd);
  s32 unix_fd = open(filename.chars, O_RDONLY);
  StoreFieldInt(fd, "fd", unix_fd);

  if (unix_fd < 0) {
    // TODO use errno to give a better error message
    raise_vm_exception(thread, STR("java/io/FileNotFoundException"), hslc(filename));
  }

  free_heap_str(filename);
  return value_null();

on_oom:
  return value_null();
}

DECLARE_NATIVE("java/io", FileInputStream, read0, "()I") {
  DCHECK(argc == 0);
  // this method does no allocations or yielding, so we can use the same pointer
  obj_header *fd = LoadFieldObject(obj->obj, "java/io/FileDescriptor", "fd");
  DCHECK(fd);
  s32 unix_fd = LoadFieldInt(fd, "fd");
  if (unix_fd < 0) {
    raise_vm_exception(thread, STR("java/io/FileNotFoundException"), STR("File not found"));
    return value_null();
  }

  int length = 1;
  char res;

  int bytes_read;
  if (unix_fd == 0 && thread->vm->read_stdin) {
    bytes_read = thread->vm->read_stdin(&res, length, thread->vm->stdio_override_param);
  } else {
    bytes_read = (s32)read(unix_fd, &res, length);
  }

  if (bytes_read < 0) {
    raise_vm_exception(thread, STR("java/io/IOException"), STR("Error reading file"));
    return value_null();
  }

  // read() returns 0..255. A plain char is signed here, with which the byte 0xFF would look like the end of the file
  return (stack_value){.i = bytes_read == 0 ? -1 : (int)(u8)res};
}

DECLARE_NATIVE("java/io", FileInputStream, readBytes, "([BII)I") {
  DCHECK(argc == 3);
  // this method does no allocations or yielding, so we can use the same pointer
  obj_header *fd = LoadFieldObject(obj->obj, "java/io/FileDescriptor", "fd");
  DCHECK(fd);
  s32 unix_fd = LoadFieldInt(fd, "fd");
  if (unix_fd < 0) {
    raise_vm_exception(thread, STR("java/io/FileNotFoundException"), STR("File not found"));
    return value_null();
  }

  obj_header *array = args[0].handle->obj;
  if (!array) {
    raise_null_pointer_exception(thread);
    return value_null();
  }

  s32 offset = args[1].i;
  s32 length = args[2].i;

  if (offset < 0 || length < 0 || (s64)offset + length > ArrayLength(array)) {
    raise_vm_exception_no_msg(thread, STR("java/lang/ArrayIndexOutOfBoundsException"));
    return value_null();
  }

  char *buf = ArrayData(array) + offset;

  s32 bytes_read;
  if (unix_fd == 0 && thread->vm->read_stdin) {
    bytes_read = thread->vm->read_stdin(buf, length, thread->vm->stdio_override_param);
  } else {
    bytes_read = (s32)read(unix_fd, buf, length);
  }

  if (bytes_read < 0) {
    raise_vm_exception(thread, STR("java/io/IOException"), STR("Error reading file"));
    return value_null();
  }
  return (stack_value){.i = bytes_read == 0 ? -1 : bytes_read};
}

DECLARE_NATIVE("java/io", FileInputStream, close0, "()V") {
  // this method does no allocations or yielding, so we can use the same pointer
  obj_header *fd = LoadFieldObject(obj->obj, "java/io/FileDescriptor", "fd");
  DCHECK(fd);

  s32 unix_fd = LoadFieldInt(fd, "fd");
  if (unix_fd != -1)
    close(unix_fd);
  StoreFieldInt(fd, "fd", -1);

  return value_null();
}

DECLARE_NATIVE("java/io", FileInputStream, available0, "()I") {
  // this method does no allocations or yielding, so we can use the same pointer
  obj_header *fd = LoadFieldObject(obj->obj, "java/io/FileDescriptor", "fd");
  DCHECK(fd);
  s32 unix_fd = LoadFieldInt(fd, "fd");
  if (unix_fd == -1) {
    return (stack_value){.i = 0};
  }

  int available;

  if (unix_fd == 0 && thread->vm->poll_available_stdin) {
    available = thread->vm->poll_available_stdin(thread->vm->stdio_override_param);
  } else {
    // FIONREAD answers "size - position" for a regular file too (Linux's do_vfs_ioctl)
    if (ioctl(unix_fd, FIONREAD, &available) < 0) {
      raise_vm_exception(thread, STR("java/io/IOException"), STR("Error getting available bytes"));
      return value_null();
    }
  }

  return (stack_value){.i = (s32)available};
}

static s32 fis_fd(object stream) { return LoadFieldInt(LoadFieldObject(stream, "java/io/FileDescriptor", "fd"), "fd"); }

static stack_value raise_fis_error(vm_thread *thread, const char *what) {
  INIT_STACK_STRING(msg, 256);
  msg = bprintf(msg, "%s: %s", what, strerror(errno));
  raise_vm_exception(thread, STR("java/io/IOException"), msg);
  return value_null();
}

// readAllBytes, readNBytes, skip and transferTo ask this first, and use the length and the position only if it is true
DECLARE_NATIVE("java/io", FileInputStream, isRegularFile0, "(Ljava/io/FileDescriptor;)Z") {
  struct stat st;
  if (fstat(LoadFieldInt(args[0].handle->obj, "fd"), &st) < 0)
    return raise_fis_error(thread, "fstat failed");
  return (stack_value){.i = S_ISREG(st.st_mode)};
}

DECLARE_NATIVE("java/io", FileInputStream, length0, "()J") {
  struct stat st;
  if (fstat(fis_fd(obj->obj), &st) < 0)
    return raise_fis_error(thread, "GetLength failed");
  return (stack_value){.l = st.st_size};
}

DECLARE_NATIVE("java/io", FileInputStream, position0, "()J") {
  off_t position = lseek(fis_fd(obj->obj), 0, SEEK_CUR);
  if (position < 0)
    return raise_fis_error(thread, "Seek failed");
  return (stack_value){.l = position};
}

// Can move past the end of the file, as in the JDK. Returns the distance moved
DECLARE_NATIVE("java/io", FileInputStream, skip0, "(J)J") {
  s32 fd = fis_fd(obj->obj);
  off_t before = lseek(fd, 0, SEEK_CUR);
  if (before < 0)
    return raise_fis_error(thread, "Seek error");
  off_t after = lseek(fd, (off_t)args[0].l, SEEK_CUR);
  if (after < 0)
    return raise_fis_error(thread, "Seek error");
  return (stack_value){.l = after - before};
}
