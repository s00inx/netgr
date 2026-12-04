#include "ns.h"

#include <asm-generic/errno.h>
#include <stdio.h>
#include <string.h>

// note tbf.latency >= netem.delay -> drop

// link_* funcs works ONLY in current ns
// use ns_enter/exit to execute in different ns

// configure netem to link via link_set_netem func
// to set netem user should describe netem in struct link_netem
// then apply this to kernel by link_set_netem function
// there is 1 tc qdisc for interface so every new link_set_netem replacing old
// qdisc and making new based on link_netem, for netem + tbf on 1 iface i use
// tbf->netem hierarchy

static int hhandle = 0;
static int auto_handle() { return ++hhandle; }

static int class_id = 0;
static int auto_classid() {
  class_id += 10;
  return class_id;
}

// set htb for iface / allows to set many classes with own queues/netems
// returns handle for htb (root)
int link_set_htb(const char *ifname, int def) {
  char cmd[256];
  int h = auto_handle();
  snprintf(cmd, sizeof(cmd),
           "tc qdisc add dev %s root handle %d: htb default %d", ifname, h,
           def);

  fprintf(stderr, "%s\n", cmd);
  int r = exec_in_str(cmd);
  if (r < 0) {
    return r;
  }

  return h;
}

// create htb class for qdisc, it is necessary when htb is used
// returns class_id
int link_htb_class(const char *ifname, int htb_handle, int rate_kb,
                   int ceil_kb) {
  char cmd[256];
  int c = auto_classid();
  snprintf(cmd, sizeof(cmd),
           "tc class add dev %s parent %d: classid %d:%d htb rate %dkbit ceil "
           "%dkbit",
           ifname, htb_handle, htb_handle, c, rate_kb, ceil_kb);

  fprintf(stderr, "%s\n", cmd);
  int r = exec_in_str(cmd);
  if (r < 0) {
    return r;
  }

  return c;
}

// apply filter to htb
int link_htb_filter(const char *ifname, int htb_handle, int classid, int prio,
                    const char *match, const char *v) {
  const char *mask;
  if (strcmp(match, "sport") == 0 || strcmp(match, "dport") == 0) {
    mask = "0xffff";
  } else {
    mask = NULL;
  }

  char cmd[256];
  if (mask[0]) {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent %d: protocol ip prio %d "
             "u32 match ip %s %s %s flowid %d:%d",
             ifname, htb_handle, prio, match, v, mask, htb_handle, classid);
  } else {
    snprintf(cmd, sizeof(cmd),
             "tc filter add dev %s parent %d: protocol ip prio %d "
             "u32 match ip %s %s flowid %d:%d",
             ifname, htb_handle, prio, match, v, htb_handle, classid);
  }

  fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}

// set current netem parameters to link via link ifname
//  netem is classless so only parent <parent:classid> can be passed, no child
//  qdiscs, if netem is "root" qdisc (no tbf on iface), 0 should be passed to
//  parent, for tbf only class is :1 so for tbf only 1 should be passed to
//  classid; htb and classes will be added soon
int link_set_netem(const char *ifname, const struct link_qdisc *p,
                   uint8_t replace, const int parent, const int classid) {
  // handle qisc order properly before building command
  char hie[64];
  int h = auto_handle();
  if (parent < 0) {
    return -EINVAL;
  } else if (parent == 0) {
    snprintf(hie, sizeof(hie), "root");
  } else {
    snprintf(hie, sizeof(hie), "parent %d:%d handle %d:", parent, classid, h);
  }

  char cmd[256];
  // delete netem for link
  if (p == NULL) {
    return 0;
  }

  size_t off = 0;
  int n = snprintf(cmd + off, sizeof(cmd) - off, "tc qdisc add dev %s %s netem",
                   ifname, hie);
  if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
    return -ENAMETOOLONG;
  }
  off += (size_t)n;

  // delay + jitter
  if (p->delay > 0 || p->jitter > 0) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " delay %dms", p->delay);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;

    if (p->jitter > 0) {
      n = snprintf(cmd + off, sizeof(cmd) - off, " %dms", p->jitter);
      if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
        return -ENAMETOOLONG;
      }
      off += (size_t)n;
    }
  }

  // loss — %
  if (p->loss > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " loss %g%%", p->loss);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // duplicate — %
  if (p->duplicate > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " duplicate %g%%", p->duplicate);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // corrupt — %
  if (p->corrupt > 0.0f) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " corrupt %g%%", p->corrupt);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  // limit
  if (p->limit > 0) {
    n = snprintf(cmd + off, sizeof(cmd) - off, " limit %d", p->limit);
    if (n < 0 || (size_t)n >= sizeof(cmd) - off) {
      return -ENAMETOOLONG;
    }
    off += (size_t)n;
  }

  fprintf(stderr, "%s\n", cmd);
  int r = exec_in_str(cmd);
  if (r < 0) {
    return r;
  }

  return h;
}

enum link_cond { LC_NONE, LC_WIFI, LC_LTE, LC_3G, LC_SATTELITE };

// set bandwith in kilobits to link
// note: there is only 1 qdisc that can exist on interface so we need to compose
// netem and tbf, no struct for it, just int, handle is class id for tbf
int link_set_tbf(const char *ifname, struct link_qdisc *q, const int handle) {
  char hie[64] = {0};
  if (handle < 0) {
    return -EINVAL;
  } else if (handle == 0) {
    snprintf(hie, sizeof(hie), "root");
  } else {
    snprintf(hie, sizeof(hie), "root handle %d:", handle);
  }

  if (q->burst_kb == 0) {
    q->burst_kb = q->rate_kb / 8 / 100;
    if (q->burst_kb < 32) {
      q->burst_kb = 32;
    }
  }

  char cmd[256];
  snprintf(cmd, sizeof(cmd),
           "tc qdisc add dev %s %s tbf rate %dkbit burst %dkbit latency 400ms",
           ifname, hie, q->rate_kb, q->burst_kb);

  fprintf(stderr, "%s\n", cmd);
  return exec_in_str(cmd);
}
