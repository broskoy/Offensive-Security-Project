#!/usr/bin/env python3
"""
Host-side decoder for the Teensy nRF24 promiscuous sniffer.

The firmware dumps raw 32-byte candidates. Almost all of them are garbage
(random noise that happened to match a preamble). This script does the real
work: for each candidate it tries to parse a valid Enhanced ShockBurst frame
and verifies it with the ESB CRC. Only CRC-valid frames survive, and the
address that shows up repeatedly while YOUR mouse is moving is your target.

Usage:
    python3 sniff_decode.py /dev/ttyACM0
    (Ctrl-C to print the ranked address summary.)

Needs pyserial:  pip install pyserial   (or read from a saved log, see --file)

NOTE: ESB CRC details vary by device — most use CRC16-CCITT (poly 0x1021,
init 0xFFFF) over address+PCF+payload. Some budget radios use a 1-byte CRC or
a different init. If nothing validates, that's the first knob to turn (see
CRC_LEN / CRC_INIT below), and cross-check against BastilleResearch/mousejack
and phikshun/uC_mousejack which have battle-tested versions of this logic.
"""
import sys, collections, argparse

ADDR_LEN   = 5        # assume 5-byte address (mice almost always 5)
CRC_LEN    = 16       # bits; try 8 if 16 never validates
CRC_POLY   = 0x1021
CRC_INIT   = 0xFFFF
MAX_SHIFT  = 8        # bit-alignment search window

def bits(bs):
    out = []
    for b in bs:
        for i in range(7, -1, -1):
            out.append((b >> i) & 1)
    return out

def bits_to_int(b):
    v = 0
    for x in b:
        v = (v << 1) | x
    return v

def bits_to_bytes(b):
    return bytes(bits_to_int(b[i:i+8]) for i in range(0, len(b) - len(b) % 8, 8))

def crc(bitlist, width=CRC_LEN):
    reg = CRC_INIT
    topmask = 1 << (width - 1)
    full = (1 << width) - 1
    for bit in bitlist:
        top = (reg >> (width - 1)) & 1
        reg = (reg << 1) & full
        if top ^ bit:
            reg ^= CRC_POLY
    return reg

def recover(payload32):
    """Return list of (address_bytes, length, pid, payload_bytes) that CRC-check."""
    b = bits(payload32)
    found = []
    header = ADDR_LEN * 8 + 9          # address + 9-bit PCF
    for shift in range(MAX_SHIFT):
        s = b[shift:]
        if len(s) < header + CRC_LEN:
            continue
        length = bits_to_int(s[ADDR_LEN*8 : ADDR_LEN*8 + 6])   # PCF length field (6 bits)
        if length == 0 or length > 32:
            continue
        pid = bits_to_int(s[ADDR_LEN*8 + 6 : ADDR_LEN*8 + 8])
        pstart = header
        pend   = pstart + length * 8
        cend   = pend + CRC_LEN
        if cend > len(s):
            continue
        want = bits_to_int(s[pend:cend])
        if crc(s[0:pend]) == want:
            addr = bits_to_bytes(s[0:ADDR_LEN*8])
            payl = bits_to_bytes(s[pstart:pend])
            found.append((addr, length, pid, payl))
    return found

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port", nargs="?", help="serial port, e.g. /dev/ttyACM0")
    ap.add_argument("--file", help="read a saved serial log instead of a live port")
    args = ap.parse_args()

    if args.file:
        lines = open(args.file, "r", errors="replace")
    else:
        import serial
        lines = serial.Serial(args.port, 115200, timeout=1)

    addr_hits = collections.Counter()          # address -> count
    addr_ch   = collections.defaultdict(collections.Counter)  # address -> channels seen on
    try:
        for raw in lines:
            if isinstance(raw, bytes):
                raw = raw.decode("ascii", "replace")
            raw = raw.strip()
            if " : " not in raw:
                continue
            meta, hexpart = raw.split(" : ")
            try:
                rate_tag, ch = meta.split()
            except ValueError:
                continue
            try:
                cand = bytes.fromhex(hexpart)
            except ValueError:
                continue
            if len(cand) != 32:
                continue
            for addr, length, pid, payl in recover(cand):
                key = addr.hex(":")
                addr_hits[key] += 1
                addr_ch[key][int(ch)] += 1
                print(f"ch{ch:>3} rate{rate_tag}  addr {key}  len {length:2}  pid {pid}  "
                      f"payload {payl.hex(' ')}")
    except KeyboardInterrupt:
        pass

    print("\n==== ranked candidate addresses (move only YOUR mouse to confirm) ====")
    for key, n in addr_hits.most_common(15):
        chans = ",".join(str(c) for c, _ in addr_ch[key].most_common(6))
        print(f"  {key}   {n:5} frames   channels: {chans}")

if __name__ == "__main__":
    main()
