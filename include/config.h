#pragma once

#include "main.h"

// context for parser for nested config
struct parser {
  struct ngr *tp;
  int lineno;
  struct node *cur_node;
};

void reset_parser(struct parser *p) { p->cur_node = NULL; }

// handle.c - handlers with signature (parser *, char *[], int)
struct handler {
  const char *kw;
  int (*fn)(struct parser *, char *[], size_t);
};
extern struct handler h[];

int handle_dev(struct parser *p, char *tok[], size_t n);
int handle_link(struct parser *p, char *tok[], size_t n);
int handle_bridge(struct parser *p, char *tok[], size_t n);
