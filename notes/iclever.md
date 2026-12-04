USB fingerprinting of the dongle we have on hand (iClever budget mouse) based on what it advertises (`lsusb -v` / `usbhid-dump` descriptors) plus live confirmation over the kernel's input layer.

- Compx 2.4G Receiver (the OEM radio inside the iClever mouse)
- `lsusb`: `ID 25a7:fa61` — note: the local `usb.ids` database mislabels this as "Elecom Co., Ltd MR-K013 Multicard Reader"; the device's own string descriptors say `Compx` / `2.4G Receiver`. Not a real finding, just a stale/reused VID:PID entry in the database.
- Full Speed (12 Mbps), bus-powered (100 mA), 2 HID interfaces.

| Interface | Protocol | Report desc. len | Endpoint |
|-----------|----------|------------------|----------|
| 0 | Keyboard (boot, no report ID) | 57 B | 0x81 IN |
| 1 | Mouse (composite: mouse + vendor + consumer + system ctrl + vendor + feature, multiplexed via Report ID) | 215 B | 0x82 IN |

A mouse receiver that exposes a clean keyboard HID interface — the surface that makes injected keystrokes land. Interface 0 is a textbook 8-byte boot keyboard (`[modifiers][reserved][key1..key6]`), same shape as the Razer's, which is the format a successful injection must reproduce on the host.

Interface 1 packs six report types behind a leading Report ID byte:
- ID 1 (8 B): mouse — buttons (1 B, 5 bits used) + X int16 LE (2 B) + Y int16 LE (2 B) + wheel int8 (1 B) + AC Pan int8 (1 B)
- ID 2 (8 B): vendor-defined, 7-byte raw input blob
- ID 3 (2 B): system control — 3 bits (sleep/wake/power) + padding
- ID 4 (2 B): vendor-defined, 1-byte input
- ID 5 (3 B): consumer control — 16-bit usage code (media keys)
- ID 6 (8 B): vendor-defined feature report (config/output channel, not an input stream)

Confirmed live over the kernel's own evdev layer (`/dev/input/eventN` for this VID:PID): button codes `90001` / `90002` reported by `evtest` = Left / Right, matching the 5-button bitmap in byte 0 of Report ID 1. One gotcha hit while testing: this mouse supports both 2.4GHz and Bluetooth — if it's in Bluetooth mode it bypasses this dongle entirely and the dongle will look completely dead (zero USB traffic) even while the mouse itself works fine on-screen. Confirm 2.4GHz mode before trusting a "silent" result.

Raw HID report descriptors (`usbhid-dump -e descriptor`, interfaces 0 and 1 of `25a7:fa61` only — a third block from bus device 064 in the raw dump is an unrelated USB hub, not this device):

```
003:070:001:DESCRIPTOR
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

003:070:000:DESCRIPTOR
 05 01 09 06 A1 01 05 08 19 01 29 03 15 00 25 01
 75 01 95 03 91 02 95 05 91 01 05 07 19 E0 29 E7
 95 08 81 02 75 08 95 01 81 01 05 07 19 00 2A FF
 00 26 FF 00 95 06 81 00 C0
```

Verdict: like the Razer, this dongle exposes a genuine injectable keyboard surface — if anything a richer one, since the mouse interface itself also carries media-key and power-control reports on top of the plain pointer data. Unlike the Razer though, the budget OEM angle (Areson/Compx, no public teardown) means the radio chip underneath is still unconfirmed — need the physical teardown (read the chip markings) and the actual RF capture (Phase 2, now that the nRF24L01+ module is in hand) to know if it's really ESB/hearable, same as the open question already flagged for this device in `documentation.md`.
