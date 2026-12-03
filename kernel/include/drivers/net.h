#ifndef SONION_NET_H
#define SONION_NET_H
#include <stdint.h>
typedef struct {
    int      present, link_up;
    uint8_t  mac[6];
    uint32_t ip, gw, mask, rx_pkts, tx_pkts;
} SonionNetStatus;
void net_init(void);
void net_poll(void);
int  net_link_up(void);
void net_get_status(SonionNetStatus *out);
int  net_ping(uint32_t dst_ip, uint32_t timeout_ms);
int  net_dns_resolve(const char *host, uint32_t *out_ip);
int  net_tcp_connect(uint32_t dst_ip, uint16_t dst_port);
int  net_tcp_send(const void *data, uint16_t len);
int  net_tcp_recv(void *buf, uint16_t max_len, uint32_t timeout_ms);
void net_tcp_close(void);
#endif