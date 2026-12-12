#define _GNU_SOURCE

#include "main.h"
#include "qos.h"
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

// TODO: make delete logic for old qdiscs

// idk temporary
#define OK(expr)                                                               \
  do {                                                                         \
    int _r = (expr);                                                           \
    if (_r < 0)                                                                \
      return _r;                                                               \
  } while (0)

int link_qos_apply(const char *ifname, const struct qos_root *qr) {
  int r, i;

  OK(link_set_htb(ifname, qr));

  // create classes first
  for (i = 0; i < qr->n_cl; i++) {
    const struct qos_class *c = &(qr->cl[i]);
    OK(link_htb_class(ifname, c));

    if (qr->cl[i].child_on) {
      OK(link_set_netem(ifname, c->qdisc));
    }
  }

  for (r = 0; r < qr->n_fi; r++) {
    const struct qos_filter *cf = &(qr->fi[r]);
    OK(link_htb_filter(ifname, cf));
  }

  return 0;
}
