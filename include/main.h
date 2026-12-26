#pragma once

// shared header for all .c , will be splitted into internal/external soon

#include "qos.h"
#include <net/if.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdint.h>

#include <libmnl/libmnl.h>
#include <sys/types.h>

#define NODE_NAMESIZE 64
#define MNL_SKBUFSZ                                                            \
  2048 // MNL_SKBUFSZ is macro so i can't use vla for stack arrays
#define NGR_LIST_SIZE 64

enum node_kind { ND_DEV, ND_ROUTER };

struct node {
  enum node_kind kind;
  char name[NODE_NAMESIZE]; // for log/debug
  int fd;                   // namespace fd

  struct iface *ifs[8]; // 8 for mvp / linked list for project
  size_t n_if;
};

enum edge_kind { LINK_UP, LINK_DOWN };

// edge with 2 states, 1st with names, 2nd with ptrs to nodes
struct edge {
  enum edge_kind kind;
  uint8_t handled;

  union {
    struct not_handled {
      char a_name[NODE_NAMESIZE];
      char b_name[NODE_NAMESIZE];
    } nh;

    struct handled {
      struct node *a;
      struct node *b;
    } h;
  };

  char br_name[IFNAMSIZ];
};

// main struct storing all nodes-link links
// do not need an dynamic array so nodes/links are stored in flat [64] array
// maybe will rework it soon
struct ngr {
  struct node nodes[NGR_LIST_SIZE];
  int n_nodes;

  struct edge edges[256];
  int n_edges;
};

// unified structure for ip4/6 addresses
// in struct iface, might have both -> 2 ip_addr, each for 4/6
struct ip_addr {
  uint8_t prefix;
  uint8_t ipv;
  union {
    struct in_addr ip4;
    struct in6_addr ip6;
  };
};

enum if_kind { IF_VETH, IF_BRIDGE };

struct iface {
  enum if_kind kind;

  char name[IFNAMSIZ];
  struct node *nd;

  struct ip_addr ip;
  struct ip_addr ip6;

  struct iface *link; // up/down link
  struct iface *peer; // p2p peer

  const struct qos_root *egress; // for ingress peer->egress
};

struct mnl_socket *initmnl(void);
// apply.c
int node_ns(struct node *n);
int link_qos_apply(struct iface *in, const struct qos_root *qr);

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
int if_set_master(struct mnl_socket *nl, const char *ifname,
                  const char *master_name);
int if_add_bridge(struct mnl_socket *nl, const char *name);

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
