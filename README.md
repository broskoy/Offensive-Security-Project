# Wireless HID Injection on 2.4 GHz Mouse Dongles

A team research project for the TU/e Offensive Cybersecurity course. We sniff the
radio link between a budget wireless mouse and its USB dongle, reverse-engineer the
protocol, and attempt to inject our own input — ideally keyboard HID frames — into
the dongle **over the air, with no access to the target machine**.

> ⚠️ **Scope & responsible use.** Educational, lab-only, against hardware **we own**.
> Do not point this at devices you don't control. This lives in a public repo — keep
> real capture data out of it (see §8) and check the lecturer's policy before publishing
> anything device-specific.

---

## 1. Purpose & attack model

Classic "MouseJack" (Bastille, 2016) class of bug: a 2.4 GHz HID dongle paired with a
mouse may still accept **injected keyboard frames**, because its firmware never binds
the paired device to a single HID type. Mouse movement is usually unencrypted;
keyboard traffic sometimes isn't either. If we can speak the mouse's radio protocol,
we can make the dongle type attacker-controlled keystrokes on the host.

Our angle is **not** the turnkey Crazyradio + `jackit` toolchain. We build the capture
and decoding ourselves on bare **nRF24L01+** modules, against **budget dongles with no
public packet analysis**. That reverse-engineering *is* the contribution.

```mermaid
flowchart LR
  M["Wireless mouse"] -->|"2.4 GHz ESB (GFSK)"| D["USB dongle"]
  D -->|"USB HID"| H["Host / target laptop"]
  S["Teensy 4.1 + nRF24L01+<br/>RF tap — PHASE 2/3 (the attack)"] -.->|"sniff the air"| M
  U["usbmon / Wireshark<br/>USB tap — PHASE 1 (recon only)"] -.->|"needs host access"| D
```

**The two taps are different layers — don't confuse them.** The *USB tap* reads what the
dongle emits *after* it has decoded the radio; it needs physical access to the target and
tells us nothing about the air. It is **ground-truth only**. The *RF tap* is the actual
attack surface: over the air, no host access. All real progress happens on the RF side.

### Non-goals
- Decrypting encrypted keyboard traffic (separate, hard problem).
- Attacking proprietary/non-ESB radios (see §3 — we literally can't hear them).
- Any use outside the lab.

---

## 2. Relevant protocols (brief)

- **2.4 GHz ISM band** — channels 0–125, 1 MHz spacing (2400–2525 MHz). Devices hop a
  small fixed subset.
- **GFSK** — the modulation nRF24-family radios use. A radio that uses *different*
  modulation (some PixArt/Cypress mice) is invisible to us even on the same band.
- **Nordic ShockBurst / Enhanced ShockBurst (ESB)** — the link layer. The radio builds
  packets in hardware: preamble, address, a control field, payload, CRC, plus optional
  auto-acknowledgement and retransmit. Many budget HID dongles use ESB or an
  ESB-compatible clone (e.g. Beken BK24xx).
- **nRF24L01+** — the transceiver we drive over SPI. Officially it has **no promiscuous
  mode**; §5 explains the trick we use to get one anyway.
- **USB HID** — how the dongle presents to the host (mouse + keyboard interfaces). Note
  the **RF payload format is NOT the USB HID report** — the dongle translates between
  them. Mapping one to the other is the decoding job (§6).

---

## 3. Hardware & wiring

| nRF24L01+ | Teensy 4.1 |
|-----------|------------|
| GND       | GND        |
| VCC       | 3V3        |
| CE        | 9          |
| CSN       | 10         |
| SCK       | 13         |
| MOSI      | 11         |
| MISO      | 12         |
| IRQ       | (unused)   |

> 🔌 **Mandatory:** a **10 µF capacitor across the module's VCC/GND**, right at the pins.
> nRF24 modules brown out on TX/RX current spikes from the onboard regulator — this one
> cap prevents the #1 "it randomly stops hearing" failure.

**Target constraint.** Our radio only hears ESB / ESB-compatible traffic. Before sinking
time into captures, **tear the target dongle down and read the radio chip markings**:
Nordic nRF24 / Beken BK24xx → hearable; PixArt/Cypress/Infineon GFSK or proprietary →
out of scope. The USB descriptors can't tell you this; the silkscreen can.

---

## 4. Environments & toolchain

**Firmware** — [PlatformIO](https://platformio.org/) with the Teensy platform:
```bash
pio run -t upload                 # build + flash the Teensy
pio device monitor -b 115200      # raw serial, if you want to eyeball it
```
(Arduino IDE + Teensyduino also works. Install the Teensy udev rules so upload runs
without sudo.)

**Host** — Linux + Python 3 + `pyserial`:
```bash
pip install pyserial
python3 host/sniff_decode.py /dev/ttyACM0
```

Deliberately **no RF24 library** in the sniffer: TMRh20's RF24 is built around CRC +
auto-ack + known addresses — exactly what we must disable to hear an unknown device. We
talk raw SPI registers instead. (Once the address is known we *can* switch back to RF24 in
normal mode for clean capture — see §6, "lock".)

---

## 5. Packet structures

### 5.1 Enhanced ShockBurst frame (what we're hunting on the air)

```
+----------+-----------------+-----------+------------------+-------------+
| Preamble | Address         | PCF       | Payload          | CRC         |
| 1 byte   | 3–5 bytes       | 9 bits    | 0–32 bytes       | 1–2 bytes   |
| 0xAA/55  | (mice: 5 bytes) |           |                  | (CCITT-16)  |
+----------+-----------------+-----------+------------------+-------------+

PCF (Packet Control Field), 9 bits:
  [ payload length : 6 bits ][ PID : 2 bits ][ NO_ACK : 1 bit ]
       0–32                     dedup id        ack suppression

CRC is computed over Address + PCF + Payload (not the preamble).
```

Expected traffic once you lock onto a real device, by volume:
- **Garbage** — most candidates; random RF that matched a preamble. No valid CRC.
- **Keepalive / heartbeat** — short, near-constant; sent even when idle.
- **Movement** — payload mutates as you move; carries X/Y deltas.
- **Button** — changes on click.
- **Pairing** — only during pairing.

### 5.2 USB HID reports (ground-truth reference, from our Razer capture)

**Mouse report** — interface 0, 8 bytes, no report ID:

| Bytes | Field | Encoding |
|-------|-------|----------|
| 0 | buttons 1–5 | bitmap |
| 1 | padding | — |
| 2 | AC pan | int8 |
| 3 | wheel | int8 |
| 4–5 | X delta | **int16 little-endian** |
| 6–7 | Y delta | **int16 little-endian** |

**Boot keyboard report** — 8 bytes: `[modifiers][reserved][key1..key6]`. This is the
landing format: a successful injection should surface on the host as one of these.

> These are the *USB* formats. The *RF* payload is the vendor's own format; §6 is how we
> bridge the two.

---

## 6. Essential techniques

### 6.1 Pseudo-promiscuous sniffing (the core trick)
The nRF24L01+ has no real promiscuous mode. The Goodspeed/RFStorm hack is four register
writes (`promiscSetup()` in `src/main.cpp`):

```cpp
wreg(EN_AA,     0x00);          // no auto-ack
wreg(SETUP_AW,  0x00);          // 2-byte address (datasheet: illegal; works in practice)
wregN(RX_ADDR_P0, {0xAA,0xAA}, 2);  // a preamble-LOOKING fake address
wreg(CONFIG,    0x73);          // ... with EN_CRC = 0
```
ESB frames start with an alternating `0xAA`/`0x55` preamble. A 2-byte "address" of
`0xAA 0xAA` with CRC **off** makes the radio trigger on anything that looks like a
preamble — i.e. the start of a real frame from *any* device — and dump the following 32
bytes (real address + PCF + payload + CRC) into the FIFO.

### 6.2 CRC-based frame validation
Those 32-byte blobs are mostly noise. `host/sniff_decode.py` tries every bit-alignment,
parses `[5-byte addr][9-bit PCF][payload][CRC]`, and **keeps only frames whose CRC
checks out**. That single filter removes ~all the garbage.

### 6.3 Induce-and-confirm (target isolation)
Several real addresses may appear (neighbouring peripherals). To find *yours*: wiggle
only your mouse. The address whose frame count climbs as you move is the target — the
ranked list the decoder prints is built for exactly this.

### 6.4 Data-rate & channel sweep
You don't know the rate up front. Budget mice are usually 1 Mbps or 2 Mbps, sometimes
250 kbps — reflash per rate (`RATE_CODE` in `main.cpp`) until frames validate. The
firmware hops channels 2–83 during discovery; once you know the address, camp the few
channels it actually uses.

### 6.5 USB-correlation oracle (how we actually decode)
The RF payload isn't the HID report. To map it: move the mouse a known way (slow, pure
+X), see which payload byte(s) change, and match them against the signed int16 X/Y you
confirmed on the **USB** side. Align "RF payload byte N" → "HID field I already
understand", one field at a time (X, then Y, then buttons).

### 6.6 Discover → lock (two stages)
1. **Discover** (promiscuous, CRC off): recover address + channels + data rate.
2. **Lock** (normal mode, real 5-byte address, CRC on): clean, loss-free payload stream
   for decoding. Far more reliable than staying promiscuous.

```mermaid
flowchart TD
  A["Flash promiscuous sniffer"] --> B["Sweep data rate + channels"]
  B --> C["Dump 32-byte candidates to host"]
  C --> D{"CRC valid?"}
  D -- no --> C
  D -- yes --> E["Recover 5-byte address"]
  E --> F["Induce: move OUR mouse,<br/>confirm the address that lights up"]
  F --> G["Lock: real address + CRC on,<br/>clean capture"]
  G --> H["Correlate payload vs USB ground-truth"]
  H --> I["Protocol map: X / Y / buttons / type"]
```

---

## 7. Roadmap

- **Phase 1 — USB fingerprinting (done for the Razer).** `lsusb -v` + `usbhid-dump` to
  confirm the dongle exposes a keyboard interface (the injectable surface); teardown for
  chip ID. *Deliverable: per-device USB profile + "is it even hearable?" verdict.*
- **Phase 2 — RF capture & protocol ID.** Pseudo-promiscuous sniff → recover
  address/channel/rate → decode the framing + payload. *Deliverable: a documented capture
  and protocol description per device — counts even if a device turns out encrypted or
  unhearable.*
- **Phase 3 — Injection.** Spoof the address; test injected movement, then injected
  keyboard frames. *PoC payload is benign (open an editor, type a marker string).*

---

## 8. Repo layout & what to commit

```
.
├── README.md             # this guide
├── documentation.md      # project-level objective/plan writeup
├── platformio.ini        # Teensy build config
├── src/
│   └── main.cpp          # promiscuous sniffer firmware
├── host/
│   └── sniff_decode.py   # ESB decoder / address recovery
├── docs/                 # per-device protocol notes, wiring photos
└── .gitignore
```

One board (Teensy 4.1), one `platformio.ini`/`src/` at repo root — per the team's
standardization call, we are not branching into multiple firmware targets. Each run's
results get committed under `docs/` instead of spawning new boards or new project
folders; if a target (e.g. the Razer) turns out unhearable, the firmware here is
adjusted in place rather than forked.

**Commit:** firmware, host scripts, this guide, wiring notes, your per-device protocol
findings in `docs/`, and `.gitignore`.

**Do NOT commit:**
- Build output (`.pio/`, `build/`) — in `.gitignore`.
- **Raw captures (`*.pcapng`) containing third-party RF/USB traffic** — they can include
  addresses of devices that aren't ours (a privacy issue, and repo bloat). Keep a small
  *sanitised* sample in `docs/` if you need one; use git-LFS for anything large.
- Recovered addresses of **non-lab** devices.
- Anything the course marks as restricted.

**Credit & licensing:** the repo is MIT-licensed. This reimplements public technique —
credit Bastille Research (`mousejack`) and Travis Goodspeed (pseudo-promiscuous). A
clean-room reimplementation stays MIT-compatible; **do not paste their GPL code in**, or
the repo inherits GPL and the MIT license no longer holds.

---

## 9. Caveats

- The decoder's CRC params (CRC16-CCITT, poly `0x1021`, init `0xFFFF`) are the common ESB
  case; budget radios vary (1-byte CRC, different init). If nothing validates on a device
  you can clearly hear, that's the first knob — and cross-check logic against
  `BastilleResearch/mousejack` and `phikshun/uC_mousejack`.
- `SETUP_AW = 0x00` and the `0xAA 0xAA` pseudo-address are the usual values; some radios
  catch more with `0x55 0x55`. Cheap to try both.
- No code fixes a non-ESB target. Chip ID first.
