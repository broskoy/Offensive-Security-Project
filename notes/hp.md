USB fingerprinting of the HP Wireless Mouse dongle, based on what it advertises (`lsusb -v` / `usbhid-dump` descriptors).

- `lsusb`: `ID 03f0:2141 HP, Inc HP Wireless Mouse` — this is HP's own registered vendor ID (`03f0`), not a reused/OEM VID like the Areson `25a7` dongles (iClever, Perixx). Structurally a different case from those two.
- Device string descriptors: `iManufacturer = HS6209`, `iProduct = HP Wireless Mouse`. `HS6209` is a specific chip part number, not a vague marketing string — worth treating as a real (if unverified) lead: the HS6200 family is commonly cited as a register-level clone of the Nordic nRF24L01+, which would mean our existing pseudo-promiscuous technique should apply directly if that's accurate. Not confirmed against an actual datasheet.
- `bcdUSB 2.00`, Full Speed (12 Mbps), bus-powered (100 mA), `bMaxPacketSize0 = 8` (small control packet size).
- **Only 1 HID interface** — Mouse only (boot protocol). Unlike both Areson dongles, there is no separate keyboard interface.

| Interface | Protocol | Report desc. len | Endpoint |
|-----------|----------|-------------------|----------|
| 0 | Mouse (boot) | 105 B | 0x81 IN, 8 B, 1 ms interval |

Raw HID report descriptor (`usbhid-dump -e descriptor`):

```
003:009:000:DESCRIPTOR
 06 B5 FF 09 01 A1 01 85 B5 09 02 15 00 26 FF 00
 75 08 95 07 81 02 09 02 15 00 26 FF 00 75 08 95
 07 91 02 C0 05 01 09 02 A1 01 85 02 09 01 A1 00
 05 09 19 01 29 08 15 00 25 01 95 08 75 01 81 02
 05 01 09 30 09 31 16 01 F8 26 FF 07 75 0C 95 02
 81 06 09 38 15 81 25 7F 75 08 95 01 81 06 05 0C
 0A 38 02 95 01 81 06 C0 C0
```

Decoded:

- **Report ID `0xB5` (vendor)**: 7-byte input + 7-byte output. Likely a config/pairing/battery-query channel, not something that streams during normal use.
- **Report ID `0x02` (mouse)**: 1 byte of 8 buttons, then **X/Y packed as 12-bit signed fields** (range ±2047, not the usual plain int16 — 2×12 bits = 3 bytes total, tighter than either Areson dongle), then 1 byte wheel, 1 byte AC Pan. 7 bytes wire size including the Report ID byte.
- **No keyboard usage, no boot-keyboard collection, anywhere in these 105 bytes.**

**This matters beyond just "no keyboard interface listed":** HID report descriptors are fixed at enumeration time — the host's HID stack only accepts reports matching what was declared when the device first plugged in. So even in a scenario where RF injection fully works and the dongle's firmware forwards an injected frame through, there's no declared keyboard endpoint for the OS to accept it through. **This specific HP unit is not a keyboard-injection candidate**, independent of anything found on the RF side — a different conclusion from both Areson dongles (iClever, Perixx), which did declare a real keyboard interface and remain better targets for that specific goal. Getting readable mouse *movement* over RF would still be a legitimate, useful Phase 2 result on its own, just not a path to injected keystrokes on this particular device.

## RF capture (Phase 2) — FAILED, no signal heard

Same method as the previous two devices (see `notes/iclever.md` for full methodology): nRF24 physically next to the dongle (this time on a separate laptop from the Teensy, mouse moved continuously there while the capture ran here), full automatic 6-combo sweep (3 rates x 2 pseudo-addresses, 10s each, 70s continuous capture spanning a full cycle).

Result: **one single one-off CRC hit** (`2c:51:ea:96:ad`, channel 72, rate 2M), never repeating. Same noise-level signature as every other attempt — not a real locked-on device.

## Open question, now sharper after three devices

Three different dongles tested (iClever, Perixx, HP), three different and increasingly specific "this one might be ESB" signals (ambiguous → a generic "Nordic" string → a concrete chip part number, `HS6209`), **zero repeating addresses on any of them.** At this point "three different devices all happen to use non-Nordic chips" is no longer the only — or even the most likely — explanation. Worth seriously sanity-checking the sniffer technique itself against the README's own caveat: cross-check the CRC parameters and `recover()` logic in `host/sniff_decode.py` against `BastilleResearch/mousejack` or `phikshun/uC_mousejack`, since those are battle-tested implementations of the exact same idea. The physical teardown (chip markings) on at least one of these three dongles is still the other open thread that would help disambiguate "wrong chip" from "wrong technique" — not done yet on any of them.
