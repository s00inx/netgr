#include "ns.h"
#include <arpa/inet.h>
#include <errno.h>
#include <libmnl/libmnl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

// add interface to node struct
int node_enterif(struct node *n, struct iface *iface) {
  if (n->n_if == 8) { // hardcode
    return -1;
  }

  n->ifs[n->n_if] = iface;
  n->n_if++;

  return 0;
}

int main(void) {
  int f;
  struct in_addr a;

  // init socket
  struct mnl_socket *main = initmnl();
  if (main == NULL) {
    return -1;
  }

  // 1. declare structures
  // client
  struct node n = {.name = "client"};
  if (node_apply(&n) < 0) {
    puts("cannot make node from struct");
    return -1;
  }

  // server
  struct node m = {.name = "server"};
  if (node_apply(&m) < 0) {
    puts("cannot make node from struct");
    return -1;
  }

  // router
  struct node r = {.name = "router"};
  if (node_apply(&r) < 0) {
    return -1;
  }

  // describe veth iface structures
  struct iface i0 = {.name = "veth0"};
  struct iface i1 = {.name = "veth1"};
  struct iface r_in = {.name = "r0"};
  struct iface r_out = {.name = "r1"};

  node_enterif(&n, &i0);
  node_enterif(&m, &i1);
  node_enterif(&n, &r_in);
  node_enterif(&n, &r_out);

  // 2. apply this to kernel
  // create our links
  if_connect(main, r_in.name, i0.name);
  if_connect(main, r_out.name, i1.name);

  // move link ends to nodes
  if_moveto(main, i0.name, n.fd);
  i0.ns = n.fd;
  if_moveto(main, i1.name, m.fd);
  i1.ns = m.fd;
  if_moveto(main, r_in.name, r.fd);
  r_in.ns = r.fd;
  if_moveto(main, r_out.name, r.fd);
  r_out.ns = r.fd;

  // setup interfaces from nses
  // client
  f = ns_enter(n.fd);
  struct mnl_socket *nl = initmnl();

  inet_pton(AF_INET, "10.0.0.1", &a);
  if (if_add_addr(nl, i0.name, &a, 24) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, i0.name) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, "lo") < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  inet_pton(AF_INET, "10.0.0.254", &a);
  if (if_set_gw(nl, i0.name, &a) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  printf("client: created fd = %d\n", n.fd);
  mnl_socket_close(nl);
  ns_exit(f);

  // router
  f = ns_enter(r.fd);
  nl = initmnl();

  inet_pton(AF_INET, "10.0.0.254", &a);
  if (if_add_addr(nl, r_in.name, &a, 24) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, r_in.name) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, "lo") < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  inet_pton(AF_INET, "10.0.2.254", &a);
  if (if_add_addr(nl, r_in.name, &a, 24) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, r_out.name) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (sysctl_write("/proc/sys/net/ipv4/ip_forward", "1") < 0) {
    puts("set ip forward");
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  };
  printf("router: created fd = %d\n", r.fd);

  mnl_socket_close(nl);
  ns_exit(f);

  // server
  f = ns_enter(m.fd);
  nl = initmnl();

  inet_pton(AF_INET, "10.0.2.1", &a);
  if (if_add_addr(nl, i1.name, &a, 24) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, i1.name) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  if (if_up(nl, "lo") < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  inet_pton(AF_INET, "10.0.2.254", &a);
  if (if_set_gw(nl, i1.name, &a) < 0) {
    mnl_socket_close(nl);
    ns_exit(f);
    return -1;
  }

  printf("server: created fd = %d\n", m.fd);

  mnl_socket_close(nl);
  ns_exit(f);

  int root = 1;
  if (link_set_htb(n.fd, i0.name, root) < 0) {
    printf("%s", strerror(-errno));
    return -1;
  }

  if (link_htb_class(n.fd, i0.name, root, 10, 5000, 100000) < 0) {
    printf("%s", strerror(-errno));
    return -1;
  }

  if (link_htb_class(n.fd, i0.name, root, 20, 500, 1000) < 0) {
    printf("%s", strerror(-errno));
    return -1;
  };

  int ret = link_htb_filter(n.fd, i0.name, root, 10, 1, "dport", "443");
  if (ret < 0) {
    printf("%s\n", strerror(-errno));
    return -1;
  }
  ret = link_htb_filter(n.fd, i0.name, root, 20, 1, "dport", "80");
  if (ret < 0) {
    printf("%s\n", strerror(-errno));
    return -1;
  }

  struct link_qdisc p = {
      .delay = 20,
      .jitter = 5,
  };

  link_set_netem(n.fd, i0.name, &p, 1, root, 10, 100);
  link_set_netem(n.fd, i0.name, &p, 1, root, 20, 400);

  pid_t pid = getpid();
  printf("started. pid = %d\n", pid);

  // 3. exec testing programs
  do_traceroute(n.fd, "10.0.2.1");
  // sleep for debug via sudo nsenter
  sleep(1 << 16);

  close(n.fd);
  close(m.fd);
  close(r.fd);
  return 0;
}
