/*
 * parse functions - getline -> strip -> tokenize -> validate all what can be
 * validated "in place" -> map to handler -> handle.
 */

#include "config.h"
#include "main.h"
#include <errno.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// calculate indents, write to *indent
// and return ptr to first char after indent
static char *strip_ind(char *l, int *indent) {
  int n = 0;
  while (*l == '\t') {
    l++;
    n++;
  }
  while (*l == ' ') {
    l++;
  }

  *indent = n;
  return l;
}

// split line to tokens and return n of tokens
static int line_tok(char *l, char *tok[], int max) {
  int n = 0;
  char *p = l;

  while (*p) {
    while (*p == ' ' || *p == '\t')
      p++;
    if (!*p)
      break;
    if (n >= max) {
      // it is impossible with right syntax but it should be checked anyway
      fprintf(stderr, "warn: too long line");
      return -E2BIG;
    }

    tok[n++] = p;
    while (*p && *p != ' ' && *p != '\t')
      p++;
    if (*p)
      *p++ = '\0';
  }

  return n;
}

// parse tokenized line with known indent level; return handler
int handle_line(struct parser *p, char *tok[], size_t n_tok) {
  if (!tok || n_tok < 1) {
    // line %d: ...
    return -EINVAL;
  }

  const char *kw = tok[0];
  for (int i = 0; h[i].kw; i++) {
    if (strcmp(kw, h[i].kw) == 0) {
      return h[i].fn(p, tok, n_tok);
    }
  }

  return -EINVAL;
}
