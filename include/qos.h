#pragma once

#include <stdint.h>

// kind of child (classless) queueing discipline in iface
enum qdisc_kind {
  QDISC_NETEM,
  QDISC_TBF,

  // ...
};

// unified class for classless qdisc params for exact class/iface
struct cl_qdisc {
  enum qdisc_kind kind;
  union {
    struct link_netem {
      // netem
      int delay;
      int jitter;
      int limit;
      float loss;
      float duplicate;
      float corrupt;
    } netem;

    struct link_tbf {
      // tbf
      int rate_kb;
      int burst_kb;
      int latency;
    } tbf;
  };
};

struct qos_class {
  int id;
  char *name;
  int rate_kb;
  int ceil_kb;

  struct link_qdisc *qdisc;
  uint8_t qdisc_on;
};
struct qos_filter {
  int parent;
  int classid;
  int prio;

  char *match;
  char *val;
};

// qos for ingress/egress traffic for iface
// htb based, if htb isn't needed use link_qdisc directly
struct link_qos {
  int handle;
  int def;

  struct link_class *c;
  int nc;

  struct link_filter *f;
  int nf;
};

// qdisc.c
// for setting up qdiscs on ifaces which is linked (ifname, ...)
int link_set_netem(const char *ifname, const struct link_qdisc *p,
                   uint8_t replace, const int parent, const int classid);
int link_set_tbf(const char *ifname, struct link_qdisc *q, const int handle);
int link_htb_class(const char *ifname, int htb_handle, int rate_kb,
                   int ceil_kb);
int link_htb_filter(const char *ifname, int htb_handle, int classid, int prio,
                    const char *match, const char *v);
int link_set_htb(const char *ifname, int def);
