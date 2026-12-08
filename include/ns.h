#pragma once

// shared header for all .c , will be splitted into internal/external soon

#include <net/if.h>
#include <netinet/in.h>
#include <stdint.h>

#include <libmnl/libmnl.h>

#define NODE_NAMESIZE 64
#define MNL_SKBUFSZ                                                            \
  2048 // MNL_SKBUFSZ is macro so i can't use vla for stack arrays

// node for net graph
struct node {
  char name[NODE_NAMESIZE]; // for log/debug

  int fd;               // namespace fd
  struct iface *ifs[8]; // 8 for mvp / linked list for project
  size_t n_if;
};

// unified structure for ip4/6 addresses
// in struct iface, might have both -> 2 ip_addr, each for 4/6
struct ip_addr {
  uint8_t prefix;
  union {
    struct in_addr ip4;
    struct in6_addr ip6;
  };
};

struct iface {
  char name[IFNAMSIZ];
  struct in_addr ip; // ip in network byte order
  struct in6_addr ip6;

  uint8_t prefix;
  uint8_t prefix6;

  struct iface *gw; // gateway interface
  // egress/ingress tc

  int ns; // where is iface; basically node fd
};

// tc netem parameters for exact link
struct link_qdisc {
  // netem
  int delay;
  int jitter;
  int limit;
  float loss;
  float duplicate;
  float corrupt;

  // tbf
  int rate_kb;
  int burst_kb;
  int latency;
};

// class for qos hierarchy
struct link_class {
  int id;
  char *name;
  int rate_kb;
  int ceil_kb;

  struct link_qdisc qdisc;
  uint8_t qdisc_on;
};

struct link_filter {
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

struct mnl_socket *initmnl();
// apply.c
int node_apply(struct node *n);

// iface.c
// netlink functions with exact interfaces (mnl_socket, iface name, ...)
int if_moveto(struct mnl_socket *nl, const char *ifname, int ns);
int if_up(struct mnl_socket *nl, const char *ifname);
int if_add_addr(struct mnl_socket *nl, const char *ifname,
                const struct in_addr *ip, uint8_t prefix);
int if_add_addr6(struct mnl_socket *nl, const char *ifname,
                 const struct in6_addr *ip6, uint8_t prefix);
int if_set_gw(struct mnl_socket *nl, const char *oif_name,
              const struct in_addr *gw);
int if_connect(struct mnl_socket *nl, const char *in_name,
               const char *out_name);

// ns.c
// functions for setting up nses
int ns_enter(int to);
int ns_exit(int to);
int ns_exec(const int ns, const char *argv[]);
int ns_exec_str(int ns, const char *cmdline);
int exec_in(const char *argv[]);
int exec_in_str(char *cmdline);
int sysctl_write(const char *to, const char *buf);

// examples.c
int do_ping(const int fd, const char *toip);
int do_traceroute(const int fd, const char *toip);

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
