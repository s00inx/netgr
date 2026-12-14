#define _GNU_SOURCE

#include "main.h"
#include "qos.h"
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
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

int if_qos_apply(struct iface *in, const struct qos_root *qr) {
  int r, i, ret;
  if ((ret = link_reset(in->name)) < 0) {
    // not return, just warn
  }

  if ((ret = link_set_htb(in->name, qr)) < 0) {
    fprintf(stderr, "link set htb: code %d (details above)", ret);
    return ret;
  };

  // create classes first
  for (i = 0; i < qr->n_cl; i++) {
    const struct qos_class c = qr->cl[i];
    if ((ret = link_htb_class(in->name, &c) < 0)) {
      return ret;
    };

    if (qr->cl[i].child_on) {
      if ((ret = link_set_child(in->name, c.qdisc)) < 0) {
        return ret;
      };
    }
  }

  for (r = 0; r < qr->n_fi; r++) {
    const struct qos_filter cf = qr->fi[r];
    if ((ret = link_htb_filter(in->name, &cf) < 0)) {
      return ret;
    };
  }

  in->egress = qr;

  return 0;
}
