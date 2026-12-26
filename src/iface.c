// low level functions that are working with netlink via libmnl
#define _GNU_SOURCE

// default headers
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/if_link.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/veth.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sched.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
// libmnl headers
#include <libmnl/libmnl.h>
// my headers
#include "main.h"

static uint32_t seq = 0;
// next sequence number for netlink messages
static uint32_t next_seq(void) { return ++seq; }

// init socket for managing netlink
struct mnl_socket *initmnl(void) {
  struct mnl_socket *nl = mnl_socket_open(NETLINK_ROUTE);
  if (mnl_socket_bind(nl, 0, MNL_SOCKET_AUTOPID) < 0) {
    mnl_socket_close(nl);
    return NULL;
  };

  return nl; // check for NULL
}

// helper for adding a nested attrs to nlmsg
static struct ifinfomsg *enterifi(struct nlmsghdr *nlh) {
  struct ifinfomsg *ifi = mnl_nlmsg_put_extra_header(nlh, sizeof(*ifi));
  ifi->ifi_family = AF_UNSPEC;
  ifi->ifi_change = 0xFFFFFFFF;

  return ifi;
}

// helper to send netlink message and check for ack
static int mnl_ack(struct mnl_socket *nl, struct nlmsghdr *nlh, char *buf,
                   const size_t buflen) {
  if (mnl_socket_sendto(nl, nlh, nlh->nlmsg_len) < 0) {
    return -errno;
  }

  ssize_t ret = mnl_socket_recvfrom(nl, buf, buflen);
  if (ret < 0)
    return -errno;

  return mnl_cb_run(buf, (size_t)ret, nlh->nlmsg_seq, mnl_socket_get_portid(nl),
                    NULL, NULL);
}

// create a pair of veth-ifaces named "in_name" and "out_name"
int if_connect(struct mnl_socket *nl, const char *in_name,
               const char *out_name) {
  if (strlen(in_name) >= IFNAMSIZ || strlen(out_name) >= IFNAMSIZ) {
    return -EINVAL;
  }

  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWLINK;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_CREATE | NLM_F_EXCL | NLM_F_ACK;
  nlh->nlmsg_seq = next_seq();

  enterifi(nlh);
  mnl_attr_put_strz(nlh, IFLA_IFNAME, in_name);

  // first nest linkinfo
  struct nlattr *li = mnl_attr_nest_start(nlh, IFLA_LINKINFO);
  mnl_attr_put_strz(nlh, IFLA_INFO_KIND, "veth");

  // iface info data 2 nest
  struct nlattr *nla = mnl_attr_nest_start(nlh, IFLA_INFO_DATA);
  // 3 nest peer
  struct nlattr *peer = mnl_attr_nest_start(nlh, VETH_INFO_PEER);

  enterifi(nlh);
  mnl_attr_put_strz(nlh, IFLA_IFNAME, out_name);

  mnl_attr_nest_end(nlh, peer);
  mnl_attr_nest_end(nlh, nla);
  mnl_attr_nest_end(nlh, li);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// move iface "ifname" to ns "ns"
int if_moveto(struct mnl_socket *nl, const char *ifname, int ns) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWLINK;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
  nlh->nlmsg_seq = next_seq();

  struct ifinfomsg *ifi = enterifi(nlh);
  ifi->ifi_index = (int)if_nametoindex(ifname);

  if (ifi->ifi_index == 0) {
    return -ENODEV; // interface not found in ns
  }

  mnl_attr_put_u32(nlh, IFLA_NET_NS_FD, (uint32_t)ns);
  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// up interface in current ns
int if_up(struct mnl_socket *nl, const char *ifname) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWLINK;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
  nlh->nlmsg_seq = next_seq();

  // use helper but change the fields
  struct ifinfomsg *ifi = enterifi(nlh);
  ifi->ifi_index = (int)if_nametoindex(ifname);
  if (ifi->ifi_index == 0)
    return -ENODEV;

  ifi->ifi_flags = IFF_UP;
  ifi->ifi_change = IFF_UP;

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// create a bridge with "name" in current ns
int if_add_bridge(struct mnl_socket *nl, const char *name) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWLINK;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_CREATE | NLM_F_EXCL | NLM_F_ACK;
  nlh->nlmsg_seq = next_seq();

  struct ifinfomsg *ifi = mnl_nlmsg_put_extra_header(nlh, sizeof(*ifi));
  ifi->ifi_family = AF_UNSPEC;
  ifi->ifi_change = 0xFFFFFFFF;

  mnl_attr_put_strz(nlh, IFLA_IFNAME, name);
  struct nlattr *li = mnl_attr_nest_start(nlh, IFLA_LINKINFO);
  mnl_attr_put_strz(nlh, IFLA_INFO_KIND, "bridge");
  mnl_attr_nest_end(nlh, li);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// connect veth-end in ns to bridge inteface via their names
int if_set_master(struct mnl_socket *nl, const char *ifname,
                  const char *master_name) {
  int ii = (int)if_nametoindex(ifname);
  int mi = (int)if_nametoindex(master_name);
  if (ii == 0 || mi == 0)
    return -ENODEV;

  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWLINK;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
  nlh->nlmsg_seq = next_seq();

  struct ifinfomsg *ifi = mnl_nlmsg_put_extra_header(nlh, sizeof(*ifi));
  ifi->ifi_family = AF_UNSPEC;
  ifi->ifi_index = ii;
  ifi->ifi_change = 0xFFFFFFFF;

  mnl_attr_put_u32(nlh, IFLA_MASTER, (uint32_t)mi);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// add ip/prefix addr to interface
int if_add_addr(struct mnl_socket *nl, const char *ifname,
                const struct in_addr *ip, uint8_t prefix) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWADDR;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | NLM_F_CREATE |
                     NLM_F_REPLACE; // replace if exist
  nlh->nlmsg_seq = next_seq();

  int ifidx = (int)if_nametoindex(ifname);
  if (ifidx == 0) {
    return -ENODEV;
  }

  struct ifaddrmsg *ifa =
      mnl_nlmsg_put_extra_header(nlh, sizeof(struct ifaddrmsg));
  ifa->ifa_family = AF_INET;
  ifa->ifa_prefixlen = prefix;
  ifa->ifa_index = (uint32_t)ifidx;
  ifa->ifa_scope = 0;

  mnl_attr_put(nlh, IFA_LOCAL, sizeof(*ip), ip);
  mnl_attr_put(nlh, IFA_ADDRESS, sizeof(*ip), ip);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// set ip 6 addr to iface in current ns
int if_add_addr6(struct mnl_socket *nl, const char *ifname,
                 const struct in6_addr *ip6, uint8_t prefix) {
  char buf[MNL_SKBUFSZ];
  memset(buf, 0, sizeof(buf));

  struct nlmsghdr *nlh = mnl_nlmsg_put_header(buf);
  nlh->nlmsg_type = RTM_NEWADDR;
  nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | NLM_F_CREATE |
                     NLM_F_REPLACE; // replace if exist
  nlh->nlmsg_seq = next_seq();

  int ifidx = (int)if_nametoindex(ifname);
  if (ifidx == 0) {
    return -ENODEV;
  }

  struct ifaddrmsg *ifa =
      mnl_nlmsg_put_extra_header(nlh, sizeof(struct ifaddrmsg));
  ifa->ifa_family = AF_INET6;
  ifa->ifa_prefixlen = prefix;
  ifa->ifa_index = (uint32_t)ifidx;
  ifa->ifa_scope = 0;

  mnl_attr_put(nlh, IFA_LOCAL, sizeof(*ip6), ip6);
  mnl_attr_put(nlh, IFA_ADDRESS, sizeof(*ip6), ip6);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}

// add default gateway
int if_set_gw(struct mnl_socket *nl, const char *oif_name,
              const struct in_addr *gw) {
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

  mnl_attr_put_u32(nlh, RTA_OIF, (uint32_t)oif);
  mnl_attr_put(nlh, RTA_GATEWAY, sizeof(*gw), gw);

  return mnl_ack(nl, nlh, buf, sizeof(buf));
}
