USB fingerprinting of the dongle we have on hand based on what it adverises plus what traffic wireshark intercepted.

- Razer Basilisk V3 X HyperSpeed
- `lsusb`: `ID 1532:00b9 Razer USA, Ltd — Razer Basilisk V3 X HyperSpeed`
- Full Speed (12 Mbps), bus-powered, 3 HID interfaces.

| Interface | Protocol | Report desc. len | Endpoint |
|-----------|----------|------------------|----------|
| 0 | Mouse | 97 B | 0x81 IN |
| 1 | Keyboard (composite: kbd + mouse + consumer + vendor) | 314 B | 0x82 IN |
| 2 | Keyboard (boot, no report ID) | 61 B | 0x83 IN |

A mouse receiver that exposes keyboard HID interfaces — the surface that
makes injected keystrokes land. Interface 2 is a textbook 8-byte boot keyboard
(`[modifiers][reserved][key1..key6]`), which is the format a successful injection must
reproduce on the host.

502 packets; mouse reports stream on ep1 (8 bytes): `[buttons][pad][pan][wheel][X int16 LE][Y int16 LE]`. Keyboard ep3 idle. This pcap is kept as the decoding oracle for Phase 2 (correlate RF payload bytes against these known USB fields). Raw capture is NOT committed (may contain third-party traffic).