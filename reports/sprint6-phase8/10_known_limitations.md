# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## Known Limitations & Future Roadmap

### 1. Known Architectural Limitations
1. **TCP Initial Sequence Number (ISN) Predictability**:
   - As documented in the Security Audit (`06_security_audit.md`), sequence numbers are generated without a hardware CSPRNG source. This represents a production security blocker that must be addressed before deployment on untrusted networks.
2. **Single Active Physical Interface (`eth0`)**:
   - While data structures support up to 4 network devices, the Network Manager UI currently targets the primary default interface (`eth0`). Multi-interface switching and bridging will be addressed in future revisions.
3. **IPv4 Only**:
   - The networking stack and Network Manager currently support IPv4 exclusively. IPv6 addressing (SLAAC, DHCPv6) is not yet supported.
4. **Physical Bare-Metal Validation**:
   - Testing has been executed within QEMU with simulated Intel e1000 hardware. Bare-metal certification requires physical target validation with real PCIe hardware.

### 2. Roadmap Towards Phase 9
- Sprint 6 Phase 9 will implement the Native HTTP/HTTPS Client Subsystem and TLS 1.3 cryptographic transport foundation.
- Transition towards full browser support and graphical web rendering in subsequent phases.
