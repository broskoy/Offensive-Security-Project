# Wireless HID Injection on 2.4 GHz Mouse Dongles

## Objective
Assess whether budget 2.4 GHz wireless mice expose an input injection attack. We passively sniff the radio link between a mouse and its USB dongle, reverse engineer the protocol, then attempt to inject our own input into the dongle. Ideally keyboard HID reports, which would turn a mouse link into arbitrary keystrokes on the host, over the air with no access to the target machine.

## Attack model
Many 2.4 GHz HID dongles use Nordic's Enhanced ShockBurst link layer, or
ESB-compatible clones (e.g. Beken BK24xx). Mouse movement packets are usually
unencrypted. Core vulnerability class: a dongle paired with a mouse may still accept
injected keyboard HID frames, because the firmware doesn't bind the paired device to a
single HID type. Prior art (for reference, not as our contribution): Bastille "MouseJack" (2016)
tooling `nrf-research-firmware` / `jackit`, nRF24 pseudo-promiscuous sniffing
(Travis Goodspeed), SySS keyboard-injection research. Our novelty is the targets
are budget dongles with no public packet analysis and building the capture and
decoding ourselves on bare nRF24L01+ modules rather than using the turnkey
Crazyradio + jackit toolchain.

## Hardware
- Otronic nRF24L01+ 2.4 GHz modules
- Driven over SPI from a Teensy 4.1 or ESP32.
- Sniffer implemented by hand (extra difficulty, and part of the novelty).
- The nRF24L01+ has no true promiscuous mode. We use the pseudo-promiscuous
  technique (short/minimum address length + preamble-like address value + CRC checking
  disabled) to catch frames from unknown devices, then recover the real 5-byte address
  and relock onto it.

## Constraints
- Radio data rate must match the target (250 kbps / 1 / 2 Mbps — swept)
- Channels 0–125 must be scanned; 
- Only ESB / ESB-compatible traffic is decodable
- A target using a non-Nordic GFSK SoC (e.g. PixArt PAW/PAR, Cypress/Infineon) is
  invisible to our radio even though it's nominally 2.4 GHz

## Target devices
| Brand   | Model                  | USB VID:PID | Vendor                  | Radio chip                                  |
|---------|------------------------|-------------|-------------------------|---------------------------------------------|
| iClever | budget mouse           | 25a7:fa61   | Areson Technology (OEM) | unconfirmed — likely nRF24 or GFSK SoC      |
| Razer   | Basilisk V3 X HyperSpeed | 1532:00b9 | Razer                   | unconfirmed — proprietary HyperSpeed |

Expectations: the Areson/iClever OEM dongle is the more promising soft target (budget,
possibly unencrypted) but may use a non-ESB SoC we can't hear. The Razer is current-gen
gaming wireless and proprietary, likely harder, possibly encrypted (treat as the stretch
target, not the first win).

## Timeline
**Phase 1 — USB fingerprinting.** `lsusb -v -d VID:PID` and `usbhid-dump` to see
what each dongle advertises to the host, specifically whether it exposes a keyboard HID
interface/collection (the surface that makes injected keystrokes land). Teardown + chip ID.

**Phase 2 — RF capture & protocol identification.** Pseudo-promiscuous sniff; recover
address, channel, data rate; decode the ESB framing (PCF: length / PID / no-ack). A
documented capture + protocol description per device is a deliverable in its own right,
even if the device turns out encrypted or unhearable.

**Phase 3 — Input injection.** Spoof the device address; test whether the dongle accepts
injected movement and, critically, injected keyboard frames. PoC payload is benign
(e.g. open a text editor and type a marker string).

## Known risks
- Keyboard traffic is often encrypted even when mouse traffic isn't; decrypting it is a
  separate, hard problem and not a goal.
- Non-ESB target chips are undetectable with the nRF24L01+.
- Some MouseJack era devices were patched; a given unit may simply not be vulnerable.
  Phase 1 treats "is it vulnerable / even hearable" as a question, not an assumption.
- Modern gaming wireless (Razer) is the least likely quick win.