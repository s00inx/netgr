#define _GNU_SOURCE

#include "ns.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <libmnl/libmnl.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

// set ip forward from dest ns
int sysctl_write(const char *to, const char *buf) {
  int fd = open(to, O_WRONLY);
  if (fd < 0) {
    return -errno;
  }

  if (write(fd, buf, 1) != 1) {
    if (close(fd) < 0) {
      return -errno;
    };

    return -errno;
  }

  close(fd);
  return 0;
}

// add default gateway
int ns_add_default_route(struct mnl_socket *nl, const char *oif_name,
                         const char *gw_ip) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWROUTE;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | NLM_F_CREATE | NLM_F_REPLACE;
  nlh->nlmsg_seq = next_seq();

  struct rtmsg *rtm = mnl_nlmsg_put_extra_header(nlh, sizeof(*rtm));
  rtm->rtm_family = AF_INET;
  rtm->rtm_dst_len = 0;
  rtm->rtm_table = RT_TABLE_MAIN;
  rtm->rtm_protocol = RTPROT_BOOT;
  rtm->rtm_scope = RT_SCOPE_UNIVERSE;
  rtm->rtm_type = RTN_UNICAST;

  int oif = (int)if_nametoindex(oif_name);
  if (oif == 0)
    return -ENODEV;

  struct in_addr gw;
  if (inet_pton(AF_INET, gw_ip, &gw) != 1)
    return -EINVAL;

  mnl_attr_put_u32(nlh, RTA_OIF, (uint32_t)oif);
  mnl_attr_put(nlh, RTA_GATEWAY, sizeof(gw), &gw);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// execute in ns
int ns_exec(const int ns, const char *argv[]) {
  if (!argv || !argv[0])
    return -EINVAL;

  pid_t p = fork();
  if (p < 0)
    return -errno;

  if (p == 0) {
    if (setns(ns, CLONE_NEWNET) < 0) {
      perror("ns_exec: setns");
      _exit(126);
    }
    execvp(argv[0], (char *const *)argv);
    perror("ns_exec: execvp");
    _exit(127);
  }

  int st;
  if (waitpid(p, &st, 0) < 0)
    return -errno;

  if (!WIFEXITED(st))
    return -ECHILD;

  int code = WEXITSTATUS(st);
  if (code == 126)
    return -EACCES; // setns fail
  if (code == 127)
    return -ENOENT; // exec fail
  return code;
}

// execute cmdline (string) in ns
// DO NOT work with ", 2 words like 1 argv, ; (use ns_exec with [] instead)
int ns_exec_str(int ns, const char *cmdline) {
  if (!cmdline) {
    return -EINVAL;
  }

  char *buf = strdup(cmdline); // strtok modifies buf
  if (!buf) {
    return -1;
  }

  const char *argv[64];
  int n_arg = 0;
  char *s = NULL;

  char *tok = strtok_r(buf, " \t\n", &s);
  while (tok && n_arg < 63) {
    argv[n_arg++] = tok;
    tok = strtok_r(NULL, " \t\n", &s);
  }
  argv[n_arg] = NULL;

  if (n_arg == 0) {
    free(buf);
    return -EINVAL;
  }
  int ret = ns_exec(ns, argv);
  free(buf);
  return ret;
}

// enter to namespace via fd
int ns_enter(int to) {
  if (to < 0)
    return -EBADF;

  int from = open("/proc/self/ns/net", O_RDONLY | O_CLOEXEC);
  if (from < 0)
    return -errno;

  if (setns(to, CLONE_NEWNET) < 0) {
    int e = errno;
    close(from);
    return -e;
  }
  return from;
}

// exit to from namespace via fd
int ns_exit(int to) {
  if (to < 0)
    return -EBADF;

  if (setns(to, CLONE_NEWNET) < 0) {
    int e = errno;
    close(to);
    return -e;
  }
  close(to);
  return 0;
}
