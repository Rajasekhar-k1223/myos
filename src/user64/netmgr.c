#include "libelsea64.h"

static void print_usage(void) {
    println("ELSEA OS Native Network Manager Utility");
    println("Usage: netmgr <command> [args...]");
    println("Commands:");
    println("  status                     - Show interface status, IP, and statistics");
    println("  dhcp                       - Renew DHCP configuration on default interface");
    println("  static <ip> <mask> <gw> <dns> - Configure static IPv4 parameters");
    println("  ping <ip> [count]          - Ping target IPv4 address using ICMP");
    println("  dns <domain>               - Perform DNS lookup diagnostic");
    println("  conns                      - Show active socket connections");
    println("  save                       - Save current configuration to /etc/elsea/network.conf");
    println("  restore                    - Restore configuration from /etc/elsea/network.conf");
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage();
        sys_exit(1);
    }

    const char* cmd = argv[1];

    if (strcmp(cmd, "status") == 0) {
        net_info_t info;
        if (sys_net_get_info(NULL, &info) != 0) {
            println("netmgr: failed to retrieve interface info");
            sys_exit(1);
        }

        println("----------------------------------------------------------------");
        printf("Interface:  %s (%s)\n", info.name, info.driver);
        printf("MAC Addr:   %02x:%02x:%02x:%02x:%02x:%02x\n",
               info.mac[0], info.mac[1], info.mac[2], info.mac[3], info.mac[4], info.mac[5]);
        printf("Link State: %s (%u Mbps, %s Duplex)\n",
               info.link_up ? "UP" : "DOWN", info.speed_mbps, info.full_duplex ? "Full" : "Half");
        printf("Mode:       %s\n", info.dhcp_enabled ? "DHCP (Active)" : "Static");
        printf("IPv4 Addr:  %u.%u.%u.%u\n", info.ip_addr[0], info.ip_addr[1], info.ip_addr[2], info.ip_addr[3]);
        printf("Netmask:    %u.%u.%u.%u\n", info.netmask[0], info.netmask[1], info.netmask[2], info.netmask[3]);
        printf("Gateway:    %u.%u.%u.%u\n", info.gateway[0], info.gateway[1], info.gateway[2], info.gateway[3]);
        printf("DNS Prim:   %u.%u.%u.%u\n", info.dns_primary[0], info.dns_primary[1], info.dns_primary[2], info.dns_primary[3]);
        printf("DNS Sec:    %u.%u.%u.%u\n", info.dns_secondary[0], info.dns_secondary[1], info.dns_secondary[2], info.dns_secondary[3]);
        println("Statistics:");
        printf("  TX Packets: %d, Bytes: %d, Errors: %d, Dropped: %d\n",
               (int)info.tx_packets, (int)info.tx_bytes, (int)info.tx_errors, (int)info.tx_dropped);
        printf("  RX Packets: %d, Bytes: %d, Errors: %d, Dropped: %d\n",
               (int)info.rx_packets, (int)info.rx_bytes, (int)info.rx_errors, (int)info.rx_dropped);
        println("----------------------------------------------------------------");
    } else if (strcmp(cmd, "dhcp") == 0) {
        println("Renewing DHCP lease...");
        int res = sys_net_dhcp_renew(NULL);
        if (res == 0) {
            println("DHCP lease renewal successful!");
        } else {
            printf("DHCP renewal failed (code %d)\n", res);
        }
    } else if (strcmp(cmd, "ping") == 0) {
        if (argc < 3) {
            println("Usage: netmgr ping <ip> [count]");
            sys_exit(1);
        }
        net_ping_req_t preq;
        memset(&preq, 0, sizeof(preq));
        struct in_addr in;
        if (!inet_aton(argv[2], &in)) {
            println("netmgr: invalid IP address format");
            sys_exit(1);
        }
        memcpy(preq.target_ip, &in.s_addr, 4);
        preq.count = (argc >= 4) ? 4 : 4;
        preq.timeout_ms = 1000;

        printf("PING %s: %d ICMP echo packets...\n", argv[2], preq.count);
        int res = sys_net_ping(&preq);
        if (res == 0 && preq.received > 0) {
            printf("--- %s ping statistics ---\n", argv[2]);
            printf("%d packets transmitted, %d received, %d%% packet loss\n",
                   preq.transmitted, preq.received, preq.loss_pct);
            printf("rtt min/avg/max = %d/%d/%d ms\n", preq.min_rtt_ms, preq.avg_rtt_ms, preq.max_rtt_ms);
        } else {
            printf("Ping failed: host unreachable or timed out\n");
        }
    } else if (strcmp(cmd, "dns") == 0) {
        if (argc < 3) {
            println("Usage: netmgr dns <domain>");
            sys_exit(1);
        }
        net_dns_req_t dreq;
        memset(&dreq, 0, sizeof(dreq));
        strncpy(dreq.domain, argv[2], sizeof(dreq.domain) - 1);
        dreq.timeout_ms = 2000;

        printf("Querying DNS for '%s'...\n", dreq.domain);
        int res = sys_net_dns_lookup(&dreq);
        if (res == 0) {
            printf("Name:    %s\n", dreq.domain);
            printf("Address: %u.%u.%u.%u (Resolved in %d ms)\n",
                   dreq.ip_out[0], dreq.ip_out[1], dreq.ip_out[2], dreq.ip_out[3], dreq.rtt_ms);
        } else {
            printf("DNS lookup failed for '%s' (code %d)\n", dreq.domain, res);
        }
    } else if (strcmp(cmd, "conns") == 0) {
        net_conn_info_t conns[32];
        int count = sys_net_get_conns(conns, 32);
        println("Active Network Connections:");
        println("  ID  PID   PROTO  STATE        LOCAL ADDRESS         REMOTE ADDRESS");
        println("----------------------------------------------------------------------");
        for (int i = 0; i < count; i++) {
            const char* pr = (conns[i].protocol == IPPROTO_TCP) ? "TCP" : "UDP";
            const char* st = "UNKNOWN";
            switch (conns[i].state) {
                case 1: st = "INIT"; break;
                case 2: st = "BOUND"; break;
                case 3: st = "LISTEN"; break;
                case 4: st = "CONNECTING"; break;
                case 5: st = "ESTABLISHED"; break;
                case 6: st = "CLOSING"; break;
                default: st = "CLOSED"; break;
            }
            printf("  %2d  %4d  %-5s  %-11s  %u.%u.%u.%u:%-5u  %u.%u.%u.%u:%-5u\n",
                   conns[i].id, conns[i].pid, pr, st,
                   conns[i].local_ip[0], conns[i].local_ip[1], conns[i].local_ip[2], conns[i].local_ip[3], conns[i].local_port,
                   conns[i].remote_ip[0], conns[i].remote_ip[1], conns[i].remote_ip[2], conns[i].remote_ip[3], conns[i].remote_port);
        }
        if (count == 0) {
            println("  (no active connections)");
        }
    } else {
        print_usage();
    }

    sys_exit(0);
    return 0;
}

