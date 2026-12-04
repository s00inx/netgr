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

int link_qos_apply(const char *ifname, struct link_qos *qos) {
  int root = link_set_htb(ifname, qos->def);
  int r, i;

  // configure classes
  for (i = 0; i < qos->nc; i++) {
    r = link_htb_class(ifname, root, qos->c[i].rate_kb, qos->c[i].ceil_kb);
    if (r < 0) {
      return r;
    }
    qos->c[i].id = r;

    if (qos->c[i].qdisc_on) {
      r = link_set_netem(ifname, &(qos->c[i].qdisc), 0, root, qos->c[i].id);
      if (r < 0) {
        return r;
      }
    }
  }

  // configure filters
  for (i = 0; i < qos->nf; i++) {
    struct link_filter *f = &(qos->f[i]);
    r = link_htb_filter(ifname, root, f->classid, f->prio, f->match, f->val);
    if (r < 0) {
      return r;
    }

    f->parent = root;
  }

  return 0;
}
