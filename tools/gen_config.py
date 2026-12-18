#!/usr/bin/env python3
"""Turn config/macros.json into a C header that is compiled into the firmware.

Usage: gen_config.py <macros.json> <out.h>
       gen_config.py --check <macros.json>     (validate only)
"""
import hashlib
import hmac
import json
import os
import re
import struct
import sys

# keyboard_layout -> (language, implied host). "de-mac" is kept for older configs.
LAYOUTS = {"us": ("LANG_US", None), "de": ("LANG_DE", None), "de-mac": ("LANG_DE", "apple")}
HOSTS = {"ask": -1, "pc": 0, "apple": 1}

ASCII = set(chr(c) for c in range(0x20, 0x7F)) | {"\n", "\t", "\r", "\b", "\x1b"}
TYPEABLE = {
    "us": ASCII,
    "de": ASCII | set("§ßäöüÄÖÜ´°€µ"),
    "de-mac": ASCII | set("§ßäöüÄÖÜ´°€µ"),
}

DEFAULT_COLORS = ["#3b82f6", "#22c55e", "#f59e0b", "#ef4444",
                  "#a855f7", "#14b8a6", "#ec4899", "#64748b"]


PIN_INPUTS = {"wheels": 0, "tilt": 1, "dial": 2, "swipe": 3}
DEFAULT_TILT_AXES = "y,-x"   # QMI8658 sits on the back of the RP2350-Touch-AMOLED-1.8
DEFAULT_KDF_ITERATIONS = 30000   # ~1 s on the RP2350
FOUR_DIGIT_INPUTS = ("tilt", "swipe")   # 4 digits shown, one is the right one; Enter submits


class ConfigError(Exception):
    pass


# --------------------------------------------------------------------------
# Crypto - must match src/crypto.c / src/vault.c
#   key  = PBKDF2-HMAC-SHA256(pin, salt, iterations, 64 bytes)
#   blob = ChaCha20(key[0:32], nonce, counter=1) XOR plaintext
#   tag  = HMAC-SHA256(key[32:64], salt || nonce || blob)
# --------------------------------------------------------------------------
def _rotl(v, n):
    return ((v << n) & 0xFFFFFFFF) | (v >> (32 - n))


def _chacha20_block(key, counter, nonce):
    s = [0x61707865, 0x3320646E, 0x79622D32, 0x6B206574,
         *struct.unpack("<8I", key), counter, *struct.unpack("<3I", nonce)]
    x = list(s)

    def qr(a, b, c, d):
        x[a] = (x[a] + x[b]) & 0xFFFFFFFF; x[d] = _rotl(x[d] ^ x[a], 16)
        x[c] = (x[c] + x[d]) & 0xFFFFFFFF; x[b] = _rotl(x[b] ^ x[c], 12)
        x[a] = (x[a] + x[b]) & 0xFFFFFFFF; x[d] = _rotl(x[d] ^ x[a], 8)
        x[c] = (x[c] + x[d]) & 0xFFFFFFFF; x[b] = _rotl(x[b] ^ x[c], 7)

    for _ in range(10):
        qr(0, 4, 8, 12); qr(1, 5, 9, 13); qr(2, 6, 10, 14); qr(3, 7, 11, 15)
        qr(0, 5, 10, 15); qr(1, 6, 11, 12); qr(2, 7, 8, 13); qr(3, 4, 9, 14)
    return struct.pack("<16I", *((x[i] + s[i]) & 0xFFFFFFFF for i in range(16)))


def chacha20_xor(key, nonce, counter, data):
    out = bytearray(data)
    for off in range(0, len(out), 64):
        ks = _chacha20_block(key, counter + off // 64, nonce)
        for i in range(min(64, len(out) - off)):
            out[off + i] ^= ks[i]
    return bytes(out)


def encrypt_blob(pin, plain, iterations):
    salt, nonce = os.urandom(16), os.urandom(12)
    key = hashlib.pbkdf2_hmac("sha256", pin.encode(), salt, iterations, 64)
    blob = chacha20_xor(key[:32], nonce, 1, plain)
    tag = hmac.new(key[32:], salt + nonce + blob, hashlib.sha256).digest()
    return salt, nonce, blob, tag


def c_bytes(name, data, per_line=16):
    rows = [", ".join(f"0x{b:02X}" for b in data[i:i + per_line]) for i in range(0, len(data), per_line)]
    return f"static const uint8_t {name}[{len(data)}] = {{\n    " + ",\n    ".join(rows) + "\n};"


def rgb565(color: str) -> int:
    m = re.fullmatch(r"#?([0-9a-fA-F]{6})", color)
    if not m:
        raise ConfigError(f"invalid color {color!r}, expected #RRGGBB")
    v = int(m.group(1), 16)
    r, g, b = (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def parse_tilt_axes(spec):
    """'x,y' / '-y,x' ...: which sensor axis (with sign) points to panel right, panel down."""
    m = re.fullmatch(r"\s*(-?)([xy])\s*,\s*(-?)([xy])\s*", str(spec))
    if not m or m.group(2) == m.group(4):
        raise ConfigError("tilt_axes must look like 'x,y', '-x,y', 'y,-x' ... (each of x and y once)")
    axis = {"x": 0, "y": 1}
    return ((axis[m.group(2)], -1 if m.group(1) else 1),
            (axis[m.group(4)], -1 if m.group(3) else 1))


def load(path):
    try:
        with open(path, encoding="utf-8") as f:
            cfg = json.load(f)
    except json.JSONDecodeError as e:
        raise ConfigError(f"{path}: invalid JSON: {e}")

    layout = cfg.get("keyboard_layout", "us")
    if layout not in LAYOUTS:
        raise ConfigError(f"keyboard_layout must be one of {sorted(LAYOUTS)}")

    host = cfg.get("default_os", LAYOUTS[layout][1] or "ask")
    if host not in HOSTS:
        raise ConfigError(f"default_os must be one of {sorted(HOSTS)}")
    cfg["default_os"] = host

    if int(cfg.get("rotation", 0)) not in (0, 90, 180, 270):
        raise ConfigError("rotation must be 0, 90, 180 or 270")

    pin = str(cfg.get("pin", ""))
    if pin and not re.fullmatch(r"[0-9]{4,12}", pin):
        raise ConfigError("pin must be empty or 4-12 digits")
    parse_tilt_axes(cfg.get("tilt_axes", DEFAULT_TILT_AXES))
    if cfg.get("pin_input", "tilt") not in PIN_INPUTS:
        raise ConfigError(f"pin_input must be one of {sorted(PIN_INPUTS)}")
    if int(cfg.get("kdf_iterations", DEFAULT_KDF_ITERATIONS)) < 1000:
        raise ConfigError("kdf_iterations must be at least 1000")

    subjects = cfg.get("subjects")
    if not isinstance(subjects, list) or not subjects:
        raise ConfigError("'subjects' must be a non-empty list")

    warnings = []
    if not pin:
        warnings.append("no 'pin' set - texts are stored UNENCRYPTED on the device")
    elif cfg.get("pin_input", "tilt") in FOUR_DIGIT_INPUTS:
        warnings.append(f"pin_input '{cfg.get('pin_input', 'tilt')}' stores the PIN in the firmware "
                        "(it shows the right digit among 4): whoever reads the flash or tries "
                        "on the device gets in easily")
    if pin and len(pin) < 8:
        warnings.append(f"pin has only {len(pin)} digits - a copied flash image could be "
                        "brute-forced quickly; 10-12 digits recommended")
    for i, subj in enumerate(subjects):
        if not subj.get("name"):
            raise ConfigError(f"subject #{i + 1} has no 'name'")
        entries = subj.get("entries")
        if not isinstance(entries, list) or not entries:
            raise ConfigError(f"subject {subj['name']!r} needs a non-empty 'entries' list")
        subj.setdefault("color", DEFAULT_COLORS[i % len(DEFAULT_COLORS)])
        rgb565(subj["color"])
        for j, e in enumerate(entries):
            if "label" not in e or "text" not in e:
                raise ConfigError(f"{subj['name']!r} entry #{j + 1} needs 'label' and 'text'")
            bad = sorted(set(e["text"]) - TYPEABLE[layout])
            if bad:
                warnings.append(f"{subj['name']} / {e['label']}: cannot type {''.join(bad)!r} "
                                f"with layout '{layout}' (will be skipped)")
    return cfg, warnings


def generate(cfg) -> str:
    # One blob with all strings, NUL-terminated, referenced by offset
    plain = bytearray()

    def add(text):
        off = len(plain)
        plain.extend(text.encode("utf-8") + b"\0")
        return off

    subjects, entries = [], []
    for subj in cfg["subjects"]:
        first = len(entries)
        name = add(subj["name"])
        for e in subj["entries"]:
            entries.append((add(e["label"]), add(e["text"])))
        subjects.append((name, rgb565(subj["color"]), first, len(subj["entries"])))

    pin = str(cfg.get("pin", ""))
    iterations = int(cfg.get("kdf_iterations", DEFAULT_KDF_ITERATIONS))

    L = []
    L.append("// GENERATED by tools/gen_config.py - do not edit, edit config/macros.json")
    L.append("#pragma once")
    L.append('#include "config_types.h"')
    L.append("")
    L.append(f"#define CFG_LANG            {LAYOUTS[cfg.get('keyboard_layout', 'us')][0]}")
    L.append(f"#define CFG_DEFAULT_HOST    ({HOSTS[cfg['default_os']]})   /* -1 = ask on the device */")
    L.append(f"#define CFG_SWAP_ISO_KEYS   {'true' if cfg.get('swap_iso_keys', False) else 'false'}")
    L.append(f"#define CFG_KEY_DELAY_MS    {int(cfg.get('key_delay_ms', 8))}")
    L.append(f"#define CFG_ROTATION        {int(cfg.get('rotation', 0))}")
    L.append(f"#define CFG_BRIGHTNESS      {max(5, min(100, int(cfg.get('brightness', 70))))}")
    eyes = cfg.get("eyes_after_s", cfg.get("dim_after_s", 30))   # dim_after_s: old name
    L.append(f"#define CFG_EYES_AFTER_S    {int(eyes)}")
    L.append(f"#define CFG_OFF_AFTER_S     {int(cfg.get('off_after_s', 300))}")
    L.append(f"#define CFG_LOCK_AFTER_S    {int(cfg.get('lock_after_s', 300))}")
    L.append(f"#define CFG_ENCRYPTED       {1 if pin else 0}")
    L.append(f"#define CFG_PIN_LEN         {len(pin)}   /* number of PIN digits */")
    shown = pin if cfg.get("pin_input", "tilt") in FOUR_DIGIT_INPUTS else ""
    L.append(f'#define CFG_PIN_SHOWN       "{shown}"   /* tilt / swipe: right digit is among the 4 shown */')
    (tx, txs), (ty, tys) = parse_tilt_axes(cfg.get("tilt_axes", DEFAULT_TILT_AXES))
    L.append(f"#define CFG_PIN_INPUT       {PIN_INPUTS[cfg.get('pin_input', 'tilt')]}   /* 0 wheels, 1 tilt, 2 dial, 3 swipe */")
    # sensor xy -> panel xy is a rotation (det +1: sensor z points into the screen)
    # or a mirror (det -1: sensor z points out of it); decides the gyro's clockwise sign
    det = txs * tys if tx == 0 else -(txs * tys)
    L.append(f"#define CFG_GYRO_CW_SIGN    ({det})")
    L.append(f"#define CFG_TILT_DEBUG      {1 if cfg.get('tilt_debug', False) else 0}")
    L.append(f"#define CFG_TILT_X_AXIS     {tx}")
    L.append(f"#define CFG_TILT_X_SIGN     ({txs})")
    L.append(f"#define CFG_TILT_Y_AXIS     {ty}")
    L.append(f"#define CFG_TILT_Y_SIGN     ({tys})")
    L.append("")
    L.append("#ifdef CFG_WANT_DATA")
    L.append(f"#define CFG_SUBJECT_COUNT {len(subjects)}")
    L.append(f"#define CFG_BLOB_SIZE {len(plain)}")
    if pin:
        salt, nonce, blob, tag = encrypt_blob(pin, bytes(plain), iterations)
        L.append(f"#define CFG_KDF_ITERATIONS {iterations}")
        L.append(c_bytes("cfg_salt", salt))
        L.append(c_bytes("cfg_nonce", nonce))
        L.append(c_bytes("cfg_tag", tag))
        L.append(c_bytes("cfg_blob", blob))
    else:
        L.append(c_bytes("cfg_blob", bytes(plain)))
    L.append("static const macro_entry_t cfg_entries[] = {")
    L.extend(f"    {{ {lab}, {txt} }}," for lab, txt in entries)
    L.append("};")
    L.append("static const macro_subject_t cfg_subjects[] = {")
    L.extend(f"    {{ {n}, 0x{c:04X}, {f}, {k} }}," for n, c, f, k in subjects)
    L.append("};")
    L.append("#endif")
    L.append("")
    return "\n".join(L)


def main(argv):
    check = len(argv) == 3 and argv[1] == "--check"
    if not check and len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    src = argv[2] if check else argv[1]
    try:
        cfg, warnings = load(src)
    except (ConfigError, OSError) as e:
        print(f"config error: {e}", file=sys.stderr)
        return 1
    for w in warnings:
        print(f"config warning: {w}", file=sys.stderr)
    if check:
        n = sum(len(s["entries"]) for s in cfg["subjects"])
        enc = "encrypted with PIN" if cfg.get("pin") else "NOT encrypted (no pin)"
        print(f"OK: {len(cfg['subjects'])} subjects, {n} entries, layout "
              f"{cfg.get('keyboard_layout', 'us')}, {enc}")
        return 0
    with open(argv[2], "w", encoding="utf-8") as f:
        f.write(generate(cfg))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
