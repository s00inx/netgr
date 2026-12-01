#define _GNU_SOURCE

#include "ns.h"
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <unistd.h>

// set up new netns fd
int node_apply(struct node *n) {
  int cur = open("/proc/self/ns/net", O_RDONLY | O_CLOEXEC);
  if (cur < 0) {
    return -errno;
  }

  if (unshare(CLONE_NEWNET) < 0) {
    close(cur);
    return -errno;
  }

  int fd = open("/proc/self/ns/net", O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    setns(cur, CLONE_NEWNET);
    close(cur);
    return -errno;
  }

  if (setns(cur, CLONE_NEWNET) < 0) {
    close(fd);
    close(cur);
    return -errno;
  };

  n->fd = fd;
  close(cur);
  return 0;
}

int iface_apply(struct iface *i) {}
