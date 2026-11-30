#pragma once

// shared header for all .c , will be splitted into internal/external soon

#include <net/if.h>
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

struct iface {
  char name[IFNAMSIZ];
  uint32_t ip; // ip in network byte order
  uint8_t prefix;

  int ns; // where is iface
};

// tc netem parameters for exact link
struct link_qdisc {
  int root; // for manage qdisc hierarchy ; soon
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

struct mnl_socket *initmnl();
int node_apply(struct node *n);

int ns_enter(int to);
int ns_exit(int to);
int sysctl_write(const char *to, const char *buf);
int ns_add_default_route(struct mnl_socket *nl, const char *oif_name,
                         const char *gw_ip);

int veth_pair(struct mnl_socket *nl, const char *in_name, const char *out_name);

int if_moveto(struct mnl_socket *nl, const char *ifname, int ns);
int if_up(struct mnl_socket *nl, const char *ifname);
int if_add_addr(struct mnl_socket *nl, const char *ifname, const char *ip,
                uint8_t prefix);

int ns_exec(const int ns, const char *argv[]);
int ns_exec_str(int ns, const char *cmdline);
int do_ping(const int fd, const char *toip);
int do_traceroute(const int fd, const char *toip);

int mnl_ack(struct mnl_socket *nl, struct nlmsghdr *nlh, char *buf,
            const size_t buflen);
struct ifinfomsg *enterifi(struct nlmsghdr *nlh);

extern uint32_t seq;
uint32_t next_seq();

int link_set_netem(int ns, const char *ifname, const struct link_qdisc *p,
                   uint8_t replace, const int parent, const int classid,
                   const int handle);
int link_set_tbf(int ns, const char *ifname, struct link_qdisc *q,
                 const int handle);
