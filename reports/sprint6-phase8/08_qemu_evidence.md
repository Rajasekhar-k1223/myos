# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## QEMU Evidence & Network Capture Analysis

### 1. QEMU Invocation Parameters
```bash
qemu-system-x86_64 \
    -M q35,accel=tcg \
    -cpu max \
    -m 2048 \
    -smp 2 \
    -bios /usr/share/ovmf/OVMF.fd \
    -drive file=uefi_disk.img,format=raw,if=none,id=disk0 \
    -device virtio-blk-pci,drive=disk0 \
    -netdev user,id=net0,net=10.0.2.0/24,dhcpstart=10.0.2.15,dns=10.0.2.3,gateway=10.0.2.2 \
    -device e1000,netdev=net0,mac=52:54:00:12:34:56 \
    -object filter-dump,id=fiter0,netdev=net0,file=reports/sprint6-phase8/evidence/test_sprint6_p8.pcap \
    -chardev stdio,id=char0,mux=on,logfile=reports/sprint6-phase8/evidence/test_sprint6_p8_serial.log \
    -serial chardev:char0 \
    -monitor unix:/tmp/qemu_netmgr_monitor.sock,server,nowait \
    -display none
```

### 2. PCAP Wire Analysis
- **Capture File**: `reports/sprint6-phase8/evidence/test_sprint6_p8.pcap`
- **Total Packets Captured**: 55 packets
- **Traffic Protocol Breakdown**:
  - `ARP (0x0806)`: Gratuitous ARP broadcasts and next-hop resolution for default gateway (`10.0.2.2`).
  - `DHCP (UDP 67/68)`: Boot-time DHCP Discover -> Offer -> Request -> ACK sequence followed by renewal handshake.
  - `ICMP (IPv4 Proto 1)`: Type 8 (Echo Request) and Type 0 (Echo Reply) exchanged with `10.0.2.2` with zero packet loss.
  - `DNS (UDP 53)`: Port 53 queries sent to `10.0.2.3` resolving `example.com`.
  - `TCP (IPv4 Proto 6)`: Synthetic stream test connections negotiating 3-way handshake and FIN tear-down.

### 3. Graphical Screendump Verification
- **Screenshot Path**: `reports/sprint6-phase8/evidence/uefi_desktop_sprint6_p8.png`
- **Dimensions**: 1280 x 800 x 32bpp
- **Content**: Visual display of the ELSEA OS LVGL v8 desktop showing the 6-app launcher, quick dock with "Network", and the active Network Manager window displaying real-time telemetry on `eth0`.
