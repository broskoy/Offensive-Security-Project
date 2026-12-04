USB fingerprinting of the Perixx-branded 2.4GHz mouse dongle, based on what it advertises (`lsusb -v` / `usbhid-dump` descriptors).

- Retail brand: Perixx. Underlying chip: `Areson Technology Corp`, same vendor as the iClever dongle (`notes/iclever.md`), different PID.
- `lsusb`: `ID 25a7:fa11 Areson Technology Corp 2.4G Wireless Receiver` — correctly labeled this time (no `usb.ids` mismatch like the iClever one had).
- Device string descriptors: `iManufacturer = Nordic`, `iProduct = 2.4G Wireless Receiver`. The "Nordic" string looked like a promising hint toward a genuine Nordic Semiconductor radio chip — **it was not borne out by the RF test below**, so treat OEM string descriptors on budget dongles as unreliable signal, not evidence.
- Full Speed (12 Mbps), bus-powered (100 mA), 2 HID interfaces.
- `bcdDevice 2.00` (vs. the iClever's `6.91`) — a different firmware/hardware revision, same reference design.

| Interface | Protocol | Report desc. len | Endpoint |
|-----------|----------|------------------|----------|
| 0 | Keyboard (boot, no report ID) | 57 B | 0x81 IN |
| 1 | Mouse (composite: mouse + vendor + consumer + system ctrl + vendor + feature, multiplexed via Report ID) | 215 B | 0x82 IN |

**The HID report descriptors are byte-for-byte identical to the iClever dongle's** (`notes/iclever.md`) — same Report-ID layout, same field widths, same everything. This confirms Areson ships the exact same reference HID firmware across at least these two retail brands/PIDs (`fa61` for iClever, `fa11` for this one). The decode mapping already worked out for the iClever applies here unchanged:

- Interface 0: clean 8-byte boot keyboard, `[modifiers][reserved][key1..key6]`, no Report ID.
- Interface 1, Report ID 1 (mouse): buttons (1 B, 5 bits) + X int16 LE (2 B) + Y int16 LE (2 B) + wheel int8 (1 B) + AC Pan int8 (1 B).
- Interface 1, Report IDs 2–6: vendor blobs, system control, consumer control, vendor feature — same as iClever.

Raw HID report descriptors (`usbhid-dump -e descriptor`, interfaces 0 and 1 of `25a7:fa11`):

```
003:104:001:DESCRIPTOR
 05 01 09 02 A1 01 09 01 A1 00 85 01 05 09 19 01
 29 05 15 00 25 01 95 05 75 01 81 02 95 01 75 03
 81 01 05 01 09 30 09 31 16 00 80 26 FF 7F 75 10
 95 02 81 06 C0 A1 00 05 01 09 38 15 81 25 7F 75
 08 95 01 81 06 C0 A1 00 05 0C 0A 38 02 95 01 75
 08 15 81 25 7F 81 06 C0 C0 06 01 FF 09 00 A1 01
 85 02 09 00 15 00 26 FF 00 75 08 95 07 81 02 C0
 05 0C 09 01 A1 01 85 05 15 00 26 3C 02 19 00 2A
 3C 02 75 10 95 01 81 00 C0 05 01 09 80 A1 01 85
 03 19 81 29 83 15 00 25 01 95 03 75 01 81 02 95
 01 75 05 81 01 C0 06 BC FF 09 88 A1 01 85 04 95
 01 75 08 15 00 26 FF 00 19 00 2A FF 00 81 00 C0
 06 02 FF 09 02 A1 01 85 06 09 02 15 00 26 FF 00
 75 08 95 07 B1 02 C0

003:104:000:DESCRIPTOR
 05 01 09 06 A1 01 05 08 19 01 29 03 15 00 25 01
 75 01 95 03 91 02 95 05 91 01 05 07 19 E0 29 E7
 95 08 81 02 75 08 95 01 81 01 05 07 19 00 2A FF
 00 26 FF 00 95 06 81 00 C0
```

## RF capture (Phase 2) — FAILED, no signal heard

Same setup and method as the iClever test (see `notes/iclever.md` for the full methodology and the firmware auto-sweep description). nRF24 right next to this dongle, mouse actively moved/clicked/scrolled continuously through each capture window.

- 2 Mbps / `0xAA 0xAA`: 1 one-off CRC hit (noise), channel 36.
- Full automatic 6-combo sweep (all 3 rates x both pseudo-addresses, 10s each, 70s continuous capture spanning a full cycle): **zero CRC-valid hits of any kind.**

No address ever repeated. Same conclusion as the iClever: this is the "no traffic at all" signature, not "traffic but unreadable" — points at a non-ESB/non-Nordic radio chip despite the hopeful "Nordic" manufacturer string, rather than at encryption. Needs the physical teardown (chip marking) to confirm, not done yet.

## Open question

Two different retail-branded dongles (iClever, Perixx), same Areson OEM reference HID design, both silent to this technique across the full combo sweep. Worth figuring out via teardown whether this specific Areson reference design uses a non-Nordic chip across the board (in which case a third budget dongle from a different OEM is unlikely to do better), or whether something about our technique/config is the actual blocker (in which case the Razer or a different-chip mouse might reveal it).
