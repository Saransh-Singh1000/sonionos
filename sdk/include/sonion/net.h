#ifndef SONION_NET_API_H
#define SONION_NET_API_H
#include "../usyscall.h"
static inline uint32_t sonion_ip4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) { return ((uint32_t)a<<24)|((uint32_t)b<<16)|((uint32_t)c<<8)|(uint32_t)d; }
static inline int sonion_net_info(UserNetInfo *out) { return sys_net_info(out); }
static inline int sonion_net_link(void) { UserNetInfo ni; return (sys_net_info(&ni) == 0 && ni.link_up) ? 1 : 0; }
static inline int sonion_ping(uint32_t dst_ip, uint32_t timeout_ms) { return sys_ping(dst_ip, timeout_ms); }
static inline int sonion_dns_resolve(const char *host, uint32_t *out_ip) { return sys_dns_resolve(host, out_ip); }
static inline int  sonion_tcp_connect(uint32_t ip, uint16_t port) { return sys_tcp_connect(ip, port); }
static inline int  sonion_tcp_send(const void *buf, uint16_t len) { return sys_tcp_send(buf, len); }
static inline int  sonion_tcp_recv(void *buf, uint16_t len, uint16_t ms) { return sys_tcp_recv(buf, len, ms); }
static inline void sonion_tcp_close(void) { sys_tcp_close(); }
#endif