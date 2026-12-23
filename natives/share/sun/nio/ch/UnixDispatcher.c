#include "bjvm_net.h"

DECLARE_NATIVE("sun/nio/ch", UnixDispatcher, init, "()V") { return value_null(); }

DECLARE_NATIVE("sun/nio/ch", UnixDispatcher, close0, "(Ljava/io/FileDescriptor;)V") {
  s32 fd = bjvm_fd_val(args[0].handle->obj);
  if (bjvm_is_fake_fd(fd)) {
    bjvm_fakefd_free(fd);
    return value_null();
  }
  if (fd >= 0)
    (void)close(fd);
  return value_null();
}

// One end of a socket pair whose other end is closed: reading from it is EOF and accepting on it fails
static int preclosed_fd(void) {
  static int fd = -1;
  if (fd < 0) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) < 0)
      return -1;
    fd = pair[0];
    close(pair[1]);
  }
  return fd;
}

// Called when a channel is closed while another thread is blocked on it. That thread only notices once its I/O returns
// and then calls close0 itself, so the descriptor must stay open until then: like the JDK's native code, put a
// preclosed socket in its place. The original socket goes away here (a listening port is free from now on), and the
// blocked thread's next attempt, at most BJVM_IO_POLL_US later, finishes instead of finding nothing to do forever
DECLARE_NATIVE("sun/nio/ch", UnixDispatcher, preClose0, "(Ljava/io/FileDescriptor;)V") {
  s32 fd = bjvm_fd_val(args[0].handle->obj);
  if (fd < 0 || bjvm_is_fake_fd(fd))
    return value_null();
  int preclosed = preclosed_fd();
  if (preclosed < 0 || dup2(preclosed, fd) < 0)
    bjvm_throw_io(thread, errno, "dup2");
  return value_null();
}
