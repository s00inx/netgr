#include "ns.h"
#include <asm-generic/errno-base.h>
#include <stdio.h>

// configure netem to link via link_set_netem func
// to set netem user should describe netem in struct link_netem
// then apply this to kernel by link_set_netem function
// there is 1 tc qdisc for interface so every new link_set_netem replacing old
// qdisc and making new based on link_netem

// tc netem parameters for exact link
struct link_netem {
  int delay;
  int jitter;
  int limit;
  float loss;
  float duplicate;
  float corrupt;
};

// set current netem parameters to link via link ifname
int link_set_netem(int ns, const char *ifname, const struct link_netem *p,
                   uint8_t replace) {
  if (replace > 0) {
    char *cmd = {0};
    snprintf(cmd, 64, "tc qdisc del dev %s root", ifname);
    if (ns_exec_str(ns, cmd) < 0) {
      return -EINVAL;
    };
  }

  // if (!p || (p->delay_ms == 0 && p->loss_pct == 0.0f && ...))
  //   return 0;

  // stack buffers for argv
  char delay_buf[32], jitter_buf[32], loss_buf[32], dup_buf[32],
      corrupt_buf[32], limit_buf[16];
  const char *argv[40];
  int n = 0;

  argv[n++] = "tc";
  argv[n++] = "qdisc";
  argv[n++] = "add";
  argv[n++] = "dev";
  argv[n++] = ifname;
  argv[n++] = "root";
  argv[n++] = "netem";

  // delay + jitter
  if (p->delay > 0 || p->jitter > 0) {
    snprintf(delay_buf, sizeof(delay_buf), "%dms", p->delay);
    argv[n++] = "delay";
    argv[n++] = delay_buf;
    if (p->jitter > 0) {
      snprintf(jitter_buf, sizeof(jitter_buf), "%dms", p->jitter);
      argv[n++] = jitter_buf;
    }
  }

  // loss — %
  if (p->loss > 0.0f) {
    snprintf(loss_buf, sizeof(loss_buf), "%g%%", p->loss);
    argv[n++] = "loss";
    argv[n++] = loss_buf;
  }

  // duplicate — %
  if (p->duplicate > 0.0f) {
    snprintf(dup_buf, sizeof(dup_buf), "%g%%", p->duplicate);
    argv[n++] = "duplicate";
    argv[n++] = dup_buf;
  }

  // corrupt — %
  if (p->corrupt > 0.0f) {
    snprintf(corrupt_buf, sizeof(corrupt_buf), "%g%%", p->corrupt);
    argv[n++] = "corrupt";
    argv[n++] = corrupt_buf;
  }

  // limit
  if (p->limit > 0) {
    snprintf(limit_buf, sizeof(limit_buf), "%d", p->limit);
    argv[n++] = "limit";
    argv[n++] = limit_buf;
  }

  argv[n++] = NULL;
  return ns_exec(ns, argv);
}
