#include "qos.h"
#include "main.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// TODO: make proper rollbacks, error handling and resource cleaning

// link_* funcs works ONLY in current ns
// use ns_enter/exit to execute in different ns

// configure netem to link via link_set_netem func
// netgr does not support nested qdsics, so parent is hardcoded 1
// which means root htb

// reset qos for iface
int link_reset(const char *ifname) {
  char cmd[256];

  snprintf(cmd, sizeof(cmd), "tc qdisc del dev %s root", ifname);
  return exec_in_str(cmd);
}

// set htb for iface / allows to set many classes with own queues/netems
int link_set_htb(const char *ifname, const struct qos_root *r) {
  char cmd[256];
  snprintf(cmd, sizeof(cmd),
           "tc qdisc add dev %s root handle 1: htb default %d", ifname,
           r->default_class); // handle 1 hardcoded for root

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// create htb class for qdisc, it is necessary when htb is used
// returns class_id
int link_htb_class(const char *ifname, const struct qos_class *c) {
  char cmd[256];
  snprintf(cmd, sizeof(cmd),
           "tc class add dev %s parent 1: classid 1:%d htb rate %dkbit ceil "
           "%dkbit",
           ifname, c->classid, c->rate_kb, c->ceil_kb);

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
  if (mask) {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent 1: protocol ip prio %d "
             "u32 match ip %s %s %s flowid 1:%d",
             ifname, f->prio, f->match, f->val, mask, f->c->classid);
  } else {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent 1: protocol ip prio %d "
             "u32 match ip %s %s flowid 1:%d",
             ifname, f->prio, f->match, f->val, f->c->classid);
  }

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// set current netem parameters to link via link ifname
// can be root or child (if parent is 0)
int link_set_netem(const char *ifname, const struct child_qdisc *cq) {
  // TODO: secure union checks and deletion
  char hie[64];
  if (cq->classid < 0) {
    return -EINVAL;
  } else if (cq->classid == 0) {
    snprintf(hie, sizeof(hie), "root");
  } else {
    snprintf(hie, sizeof(hie), "parent 1:%d handle %d:", cq->classid,
             cq->handle);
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

  // fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// set child qdisc to tc class
int link_set_child(const char *ifname, const struct child_qdisc *ch) {
  int r;

  switch (ch->kind) {
  case QDISC_NETEM:
    if ((r = link_set_netem(ifname, ch)) < 0) {
      return r;
    };
    break;
  case QDISC_TBF:
    return -EINVAL; // placeholder

  default:
    return -EINVAL;
  }

  return 0;
}

// set bandwith in kilobits to link
// note: there is only 1 qdisc that can exist on interface so we need to compose
// netem and tbf, no struct for it, just int, handle is class id for tbf
// int link_set_tbf(const char *ifname, struct child_qdisc *cq) {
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
