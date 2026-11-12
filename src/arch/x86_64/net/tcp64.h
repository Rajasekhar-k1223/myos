#ifndef ELSEA_X86_64_TCP64_H
#define ELSEA_X86_64_TCP64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define TCP_MAX_CONNS          16
#define TCP_RX_BUF_SIZE        4096
#define TCP_TX_BUF_SIZE        4096
#define TCP_DEFAULT_MSS        1460
#define TCP_DEFAULT_WINDOW     4096
#define TCP_MIN_RTO_MS         100
#define TCP_DEFAULT_RTO_MS     300
#define TCP_MAX_RETRIES        5
#define TCP_TIME_WAIT_MS       200

/* TCP Control Flags (RFC 9293 §3.1) */
#define TCP_FLAG_FIN           0x01
#define TCP_FLAG_SYN           0x02
#define TCP_FLAG_RST           0x04
#define TCP_FLAG_PSH           0x08
#define TCP_FLAG_ACK           0x10
#define TCP_FLAG_URG           0x20
#define TCP_FLAG_ECE           0x40
#define TCP_FLAG_CWR           0x80

/* TCP Option Kinds (RFC 9293 §3.1) */
#define TCP_OPT_END            0
#define TCP_OPT_NOP            1
#define TCP_OPT_MSS            2
#define TCP_OPT_WSCALE         3
#define TCP_OPT_SACK_PERM      4

/* TCP Connection States (RFC 9293 §3.3.2) */
typedef enum {
    TCP_STATE_CLOSED = 0,
    TCP_STATE_LISTEN,
    TCP_STATE_SYN_SENT,
    TCP_STATE_SYN_RECEIVED,
    TCP_STATE_ESTABLISHED,
    TCP_STATE_FIN_WAIT_1,
    TCP_STATE_FIN_WAIT_2,
    TCP_STATE_CLOSE_WAIT,
    TCP_STATE_CLOSING,
    TCP_STATE_LAST_ACK,
    TCP_STATE_TIME_WAIT
} tcp_state_t;

/* Sequence Number Modulo 2^32 Comparison Macros */
#define SEQ_LT(a, b)           ((int32_t)((a) - (b)) < 0)
#define SEQ_LEQ(a, b)          ((int32_t)((a) - (b)) <= 0)
#define SEQ_GT(a, b)           ((int32_t)((a) - (b)) > 0)
#define SEQ_GEQ(a, b)          ((int32_t)((a) - (b)) >= 0)

#pragma pack(push, 1)
typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq_num;
    uint32_t ack_num;
    uint8_t  data_offset_res;  /* High 4 bits: Data offset in 32-bit words, Low 4 bits: reserved */
    uint8_t  flags;
    uint16_t window_size;
    uint16_t checksum;
    uint16_t urgent_ptr;
} tcp_header_t;
#pragma pack(pop)

/* Transmission Control Block (TCB) */
typedef struct {
    int           id;
    tcp_state_t   state;
    uint8_t       local_ip[4];
    uint8_t       remote_ip[4];
    uint16_t      local_port;
    uint16_t      remote_port;

    /* Sequence Variables (RFC 9293 §3.3.1) */
    uint32_t      iss;          /* Initial send sequence number */
    uint32_t      snd_una;      /* Oldest unacknowledged sequence number */
    uint32_t      snd_nxt;      /* Next sequence number to be sent */
    uint32_t      snd_wnd;      /* Send window advertised by remote */
    uint32_t      snd_wl1;      /* Segment seq for last window update */
    uint32_t      snd_wl2;      /* Segment ack for last window update */

    uint32_t      irs;          /* Initial receive sequence number */
    uint32_t      rcv_nxt;      /* Next expected receive sequence number */
    uint32_t      rcv_wnd;      /* Local receive window advertised */

    uint16_t      local_mss;
    uint16_t      remote_mss;

    /* Receive Buffer */
    uint8_t       rx_buf[TCP_RX_BUF_SIZE];
    size_t        rx_head;      /* Read offset */
    size_t        rx_tail;      /* Write offset */
    size_t        rx_len;       /* Total available bytes */

    /* Transmit Buffer (Unacknowledged Send Window) */
    uint8_t       tx_buf[TCP_TX_BUF_SIZE];
    size_t        tx_len;
    uint32_t      tx_seq_start;

    /* Retransmission and Timers */
    uint64_t      rto_ticks;    /* In 10ms ticks */
    uint64_t      timer_start;
    int           retries;
    bool          timer_active;
    uint64_t      time_wait_start;

    /* RTT Estimation */
    uint32_t      srtt_ms;
    uint32_t      rttvar_ms;

    /* Passive Open Support */
    bool          is_listener;
    int           backlog;
    int           pending_conns[4];
    int           pending_count;
    int           parent_id;

    bool          in_use;
} tcp_conn_t;

typedef struct {
    uint32_t conns_attempted;   /* Active opens */
    uint32_t conns_accepted;    /* Passive opens */
    uint32_t conns_established; /* Successfully transitioned to ESTABLISHED */
    uint32_t conns_closed;      /* Graceful closes */
    uint32_t conns_aborted;     /* RST received / sent */
    uint32_t rx_segments;
    uint32_t tx_segments;
    uint32_t rx_data_bytes;
    uint32_t tx_data_bytes;
    uint32_t rx_bad_checksum;
    uint32_t rx_bad_offset;
    uint32_t rx_out_of_order;
    uint32_t rx_duplicate;
    uint32_t retransmissions;
    uint32_t timeouts;
    uint32_t zero_window_probes;
} tcp_stats_t;

/* Core Engine Functions */
void        tcp64_init(void);
uint16_t    tcp64_calculate_checksum(const uint8_t src_ip[4], const uint8_t dst_ip[4],
                                     const void* tcp_seg, size_t tcp_len);
int         tcp64_receive(net_device_t* dev, const uint8_t src_ip[4], const uint8_t dst_ip[4],
                          const uint8_t* payload, size_t len);

/* Client and Server Transport API (RFC 9293) */
int         tcp64_connect(const uint8_t remote_ip[4], uint16_t remote_port, uint16_t local_port);
int         tcp64_listen(uint16_t port, int backlog);
int         tcp64_accept(int listener_id);
int         tcp64_send(int conn_id, const void* data, size_t len);
int         tcp64_recv(int conn_id, void* buf, size_t max_len);
int         tcp64_close(int conn_id);
int         tcp64_abort(int conn_id);
tcp_state_t tcp64_get_state(int conn_id);
int         tcp64_get_info(int conn_id, uint8_t local_ip[4], uint16_t* local_port,
                           uint8_t remote_ip[4], uint16_t* remote_port);
size_t      tcp64_get_rx_len(int conn_id);
bool        tcp64_is_all_acked(int conn_id);

void        tcp64_get_stats(tcp_stats_t* out_stats);
void        tcp64_print_stats(void);
void        tcp64_test(void);

#endif /* ELSEA_X86_64_TCP64_H */

