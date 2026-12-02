# Phase 1 notes — Razer Basilisk V3 X HyperSpeed

USB fingerprinting of the dongle we had on hand. Radio-free; this is recon + ground truth,
not an attack step.

## Identity
- `lsusb`: `ID 1532:00b9 Razer USA, Ltd — Razer Basilisk V3 X HyperSpeed`
- Full Speed (12 Mbps), bus-powered, 3 HID interfaces.

## Interfaces
| Interface | Protocol | Report desc. len | Endpoint |
|-----------|----------|------------------|----------|
| 0 | Mouse | 97 B | 0x81 IN |
| 1 | Keyboard (composite: kbd + mouse + consumer + vendor) | 314 B | 0x82 IN |
| 2 | Keyboard (boot, no report ID) | 61 B | 0x83 IN |

**Key finding:** a mouse receiver that exposes keyboard HID interfaces — the surface that
makes injected keystrokes land. Interface 2 is a textbook 8-byte boot keyboard
(`[modifiers][reserved][key1..key6]`), which is the format a successful injection must
reproduce on the host.

## Live USB capture (usbmon)
502 packets; mouse reports stream on ep1 (8 bytes): `[buttons][pad][pan][wheel][X int16 LE][Y int16 LE]`.
Keyboard ep3 idle. This pcap is kept as the **decoding oracle** for Phase 2 (correlate RF
payload bytes against these known USB fields). Raw capture is NOT committed (may contain
third-party traffic).

## Verdict
Razer HyperSpeed is **proprietary and almost certainly not Nordic ESB**, so it's likely
**unhearable** with the nRF24L01+ and is the stretch target, not the first win. Confirm by
teardown (read the radio chip markings). Primary RF target should be a known-ESB budget
mouse (e.g. Areson/iClever OEM, `25a7:fa61`).
