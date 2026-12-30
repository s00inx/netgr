#include "config.h"
#include "main.h"

/*
 * resolve function is the most complicated.
 * it needs to verify all net topology deps and fill in structs to apply
 * function
 */

#include <errno.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// find node by name
static struct node *find_nd(char *name, struct ngr *g) {
  for (int i = 0; i < g->n_nodes; ++i) {
    if (strcmp(name, g->nodes[i].name) == 0) {
      return &(g->nodes[i]);
    }
  }

  return NULL;
}

// find iface by name
static struct iface *find_iface(char *name, enum if_kind k, struct node *n) {
  for (struct iface *i = n->ifaces; i; i = i->next) {
    if ((i->kind == k) && (strcmp(name, i->name) == 0)) {
      return i;
    }
  };

  return NULL;
}

// returns in_addr with .s_addr in network byte order
static struct ip_a next_subnet4(uint32_t *base, const uint8_t prefix) {
  struct ip_a net;
  net.ip.s_addr = htonl(*base);
  net.prefixlen = prefix;
  *base += (1u << (32 - prefix));
  return net;
}

// take subnet in net byte order, returns new member ip4 net byte
// order
static struct ip_a insert_subnet4(const struct ip_a subnet, const uint32_t no) {
  uint32_t sn = ntohl(subnet.ip.s_addr);
  sn += no;
  struct in_addr in_n = {htonl(sn)};
  struct ip_a net = {
      .ip = in_n,
      .prefixlen = subnet.prefixlen,
  };

  return net;
}

// resolve a parsed graph
int ngr_resolve(struct ngr *g) {
  char cut[5];
  for (int i = 0; i < g->n_edges; i++) {
    // having an egde means that nodes in 1 subnet
    // having a brigde -> 1 subnet, src <-> master iface in node
    struct edge *ce = &(g->edges[i]);

    // src is parent node, dst is child node
    // for peer there are equal, so order do not matter
    struct node *src, *dst;
    if (ce->kind == LINK_UP) {
      src = find_nd(ce->a_name, g);
      dst = find_nd(ce->b_name, g);
    } else {
      src = find_nd(ce->b_name, g);
      dst = find_nd(ce->a_name, g);
    }

    if (!src || !dst) {
      return -ENOENT;
    }

    // create ifaces if possible
    struct iface *srci = iface_alloc(src);
    if (srci == NULL) {
      return -ENOENT;
    }
    snprintf(cut, sizeof(cut), "%s", src->name);
    snprintf(srci->name, IFNAMSIZ, "%s_veth%d", cut, g->veth_cnt++);
    srci->kind = IF_VETH;

    struct iface *dsti = iface_alloc(dst);
    if (dsti == NULL) {
      return -ENOENT;
    }
    snprintf(cut, sizeof(cut), "%s", dst->name);
    snprintf(dsti->name, IFNAMSIZ, "%s_veth%d", cut, g->veth_cnt++);
    dsti->kind = IF_VETH;

    srci->link = dsti;
    dsti->link = srci;

    ce->a = srci;
    ce->b = dsti;

    struct ip_a subnet = {0};
    // if link has 3 argument, bridge name is specified,
    // but not verified if it exists in node.ifaces
    if (ce->has_bn) {
      struct iface *br = find_iface(ce->br_name, IF_BRIDGE, src);
      if (!br) {
        return -ENOENT;
      }

      if (br->ip4.ip.s_addr == 0) {
        br->subnet = next_subnet4(&g->base_sn4, 24);
        br->ip4 = insert_subnet4(subnet, 1);
        br->next_host = 2;
      }

      srci->master = br;
      srci->ip4 = (struct ip_a){0};

      dsti->ip4 = insert_subnet4(subnet, ++br->next_host);
    } else {
      subnet = next_subnet4(&g->base_sn4, 24);

      srci->ip4 = insert_subnet4(subnet, 1);
      dsti->ip4 = insert_subnet4(subnet, 2);
    }
  }

  return 0;
}
