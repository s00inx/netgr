#include "qos.h"
#include "main.h"

#include <asm-generic/errno.h>
#include <stdio.h>
#include <string.h>

// TODO: make proper rollbacks, error handling and resource cleaning

// note tbf.latency >= netem.delay -> drop

// link_* funcs works ONLY in current ns
// use ns_enter/exit to execute in different ns

// configure netem to link via link_set_netem func
// to set netem user should describe netem in struct link_netem
// then apply this to kernel by link_set_netem function
// there is 1 tc qdisc for interface so every new link_set_netem replacing old
// qdisc and making new based on link_netem, for netem + tbf on 1 iface i use
// tbf->netem hierarchy

// set htb for iface / allows to set many classes with own queues/netems
int link_set_htb(const char *ifname, const struct qos_root *r) {
  char cmd[256];
  snprintf(cmd, sizeof(cmd),
           "tc qdisc add dev %s root handle %d: htb default %d", ifname,
           r->handle, r->default_class);

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// create htb class for qdisc, it is necessary when htb is used
// returns class_id
int link_htb_class(const char *ifname, const struct qos_class *c) {
  char cmd[256];
  snprintf(cmd, sizeof(cmd),
           "tc class add dev %s parent %d: classid %d:%d htb rate %dkbit ceil "
           "%dkbit",
           ifname, c->parent, c->parent, c->classid, c->rate_kb, c->ceil_kb);

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// apply filter to htb
int link_htb_filter(const char *ifname, const struct qos_filter *f) {
  const char *mask;
  if (strcmp(f->match, "sport") == 0 || strcmp(f->match, "dport") == 0) {
    mask = "0xffff";
  } else {
    mask = NULL;
  }

  char cmd[256];
  if (mask[0]) {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent %d: protocol ip prio %d "
             "u32 match ip %s %s %s flowid %d:%d",
             ifname, f->parent, f->prio, f->match, f->val, mask, f->parent,
             f->classid);
  } else {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent %d: protocol ip prio %d "
             "u32 match ip %s %s flowid %d:%d",
             ifname, f->parent, f->prio, f->match, f->val, f->parent,
             f->classid);
  }

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// set current netem parameters to link via link ifname
// can be root or child (if parent is 0)
int link_set_netem(const char *ifname, const struct child_qdisc *cq) {
  // todo: secure union checks and deletion

  // handle qisc order properly before building command
  char hie[64];
  if (cq->parent < 0) {
    return -EINVAL;
  } else if (cq->parent == 0) {
    snprintf(hie, sizeof(hie), "root");
  } else {
    snprintf(hie, sizeof(hie), "parent %d:%d handle %d:", cq->parent,
             cq->classid, cq->handle);
  }

  char cmd[256];
  size_t off = 0;
  int n = snprintf(cmd + off, sizeof(cmd) - off, "tc qdisc add dev %s %s netem",
                   ifname, hie);
  if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
    return -ENAMETOOLONG;
  }
  off += (size_t)n;

  // delay + jitter
  if (cq->netem->delay > 0 || cq->netem->jitter > 0) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " delay %dms", cq->netem->delay);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;

    if (cq->netem->jitter > 0) {
      n = snprintf(cmd + off, sizeof(cmd) - off, " %dms", cq->netem->jitter);
      if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
        return -ENAMETOOLONG;
      }
      off += (size_t)n;
    }
  }

  // loss — %
  if (cq->netem->loss > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " loss %g%%", cq->netem->loss);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // duplicate — %
  if (cq->netem->duplicate > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " duplicate %g%%",
                 cq->netem->duplicate);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // corrupt — %
  if (cq->netem->corrupt > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " corrupt %g%%",
                 cq->netem->corrupt);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // limit
  if (cq->netem->limit > 0) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " limit %d", cq->netem->limit);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// set bandwith in kilobits to link
// note: there is only 1 qdisc that can exist on interface so we need to compose
// netem and tbf, no struct for it, just int, handle is class id for tbf
// int link_set_tbf(const char *ifname, struct link_qdisc *q, const int handle)
// {
//   char hie[64] = {0};
//   if (handle < 0) {
//     return -EINVAL;
//   } else if (handle == 0) {
//     snprintf(hie, sizeof(hie), "root");
//   } else {
//     snprintf(hie, sizeof(hie), "root handle %d:", handle);
//   }
//
//   if (q->burst_kb == 0) {
//     q->burst_kb = q->rate_kb / 8 / 100;
//     if (q->burst_kb < 32) {
//       q->burst_kb = 32;
//     }
//   }
//
//   char cmd[256];
//   snprintf(cmd, sizeof(cmd),
//            "tc qdisc add dev %s %s tbf rate %dkbit burst %dkbit latency
//            400ms", ifname, hie, q->rate_kb, q->burst_kb);
//
//   fprintf(stderr, "%s\n", cmd);
//   return exec_in_str(cmd);
// }

// set classless (child) qdisc for root
// int link_set_child() {}
