#pragma once

#include <stdint.h>

// structs for qdisc: root and child, child is classless qdiscs (like netem, tbf
// etc) root is htb this is only classful qdiscs, it can be not root but i did
// it for naming convenience

// kind of child (classless) queueing discipline in iface
enum qdisc_kind {
  QDISC_NETEM,
  QDISC_TBF,

  // ...
};

// params for netem (child)
struct qd_netem {
  // netem
  int delay;
  int jitter;
  int limit;
  float loss;
  float duplicate;
  float corrupt;
};

// params for tbf (child, use on iface)
struct qd_tbf {
  // tbf
  int rate_kb;
  int burst_kb;
  int latency;
};

// unified class for classless qdiscs params for exact class/iface
struct child_qdisc {
  int classid, handle;
  enum qdisc_kind kind;
  union {
    struct qd_netem *netem;
    struct qd_tbf *tbf;

    // ...
  };
};

// wrapper for "tc class ..."
struct qos_class {
  const char *name; // name only in program for ux
  int classid;
  int rate_kb, ceil_kb;

  struct child_qdisc *qdisc;
  uint8_t child_on;
};

// wrapper for "tc filter ..."
struct qos_filter {
  struct qos_class *c; // filter is linked to class
  int prio;

  const char *match, *val;
};

// qos main struct for ingress/egress for iface
// htb based, if htb isn't needed use child_qdisc directly
struct qos_root {
  int default_class;

  struct qos_class cl[16];
  int n_cl;

  struct qos_filter fi[32];
  int n_fi;
};

// for setting up qdiscs on ifaces which is linked (ifname, CONST params ...)
int link_reset(const char *ifname);

int link_set_netem(const char *ifname, const struct child_qdisc *cq);

int link_set_tbf(const char *ifname, const struct child_qdisc *cq);

int link_htb_class(const char *ifname, const struct qos_class *c);

int link_htb_filter(const char *ifname, const struct qos_filter *f);

int link_set_htb(const char *ifname, const struct qos_root *r);

int link_set_child(const char *ifname, const struct child_qdisc *ch);
