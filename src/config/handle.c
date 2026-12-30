/*
 * handle user keyword.
 * alloc or init needed resources.
 * return err if invalid syntax.
 */

#include "config.h"
#include "main.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// null-terminated mapping for handlers instead of hardcoded if-else
struct handler h[] = {
    {"dev", handle_dev_rt}, {"router", handle_dev_rt}, {NULL, NULL}};

void reset_parser(struct parser *p) { p->cur_node = NULL; }

// router/dev <name> - same logic in one func for convenience
int handle_dev_rt(struct parser *p, char *tok[], size_t n) {
  if (n != 2) {
    // fprintf usage example
    return -EINVAL;
  };

  int r = 0;
  if (p->tp->n_nodes == NGR_LIST_SIZE) {
    // fprintf so many nodes
    return -ENOMEM;
  }

  reset_parser(p);
  struct node *nd = &p->tp->nodes[p->tp->n_nodes++];

  // alr compared in parse_line so we can not check
  if (strcmp(tok[0], "router") == 0) {
    nd->kind = ND_ROUTER;
  } else if (strcmp(tok[0], "dev") == 0) {
    nd->kind = ND_DEV;
  };

  r = snprintf(nd->name, NODE_NAMESIZE, "%s", tok[1]);
  if (r < 0 || (size_t)r >= NODE_NAMESIZE) {
    // check if name is valid or name was cut
    return -ENAMETOOLONG;
  }

  p->cur_node = nd;
  return 0;
}

// link <dir> <name> <bridge-name>
int handle_link(struct parser *p, char *tok[], size_t n) {
  if (!tok || n < 4 || n > 5) {
    return -EINVAL;
  };

  // parse -> or <-
  uint8_t dir_to;
  if (strcmp(tok[1], "->") == 0) {
    dir_to = 0;
  } else if (strcmp(tok[1], "<-") == 0) {
    dir_to = 1;
  } else {
    // fprintf usage example
    return -EINVAL;
  };

  if (p->tp->n_edges > 256) {
    return -ENOMEM;
  }

  struct edge *e = &(p->tp->edges[p->tp->n_edges++]);

  // warn if names was cut
  snprintf(e->a_name, NODE_NAMESIZE, "%s", p->cur_node->name);
  snprintf(e->b_name, NODE_NAMESIZE, "%s", tok[2]);

  if (dir_to) {
    e->kind = LINK_DOWN;
  } else {
    e->kind = LINK_UP;
  }

  // bridge
  snprintf(e->br_name, IFNAMSIZ, "%s", tok[3]);
  return 0;
}

// br <name>
int handle_bridge(struct parser *p, char *tok[], size_t n) {
  if (!tok || n < 2 || n > 3) {
    return -EINVAL;
  }

  struct iface *br = iface_alloc(p->cur_node);
  br->kind = IF_BRIDGE;
  strncpy(br->name, tok[1], IFNAMSIZ);

  return 0;
}
