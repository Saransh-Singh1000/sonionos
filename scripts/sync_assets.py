import os, shutil, glob

os.makedirs("disk/system/icons", exist_ok=True)
for old in glob.glob("disk/system/icons/*"):
    if os.path.isfile(old):
        os.remove(old)
for ext in ("*.svg", "*.png"):
    for src in glob.glob(os.path.join("assets", "icons", ext)):
        shutil.copy2(src, os.path.join("disk", "system", "icons", os.path.basename(src)))

os.makedirs("disk/system/fonts", exist_ok=True)
for old in glob.glob("disk/system/fonts/*"):
    if os.path.isfile(old):
        os.remove(old)

wanted_fonts = {
    "JetBrainsMono-Regular.ttf",
    "JetBrainsMono-SemiBold.ttf",
    "Inter-Medium.ttf",
    "InterDisplay-SemiBold.ttf",
}
found = {}
for root, _, files in os.walk(os.path.join("assets", "fonts")):
    if "Variable" in root or "NL" in root:
        continue
    for fn in files:
        if fn in wanted_fonts and fn not in found:
            found[fn] = os.path.join(root, fn)
for fn, src in found.items():
    shutil.copy2(src, os.path.join("disk", "system", "fonts", fn))

for wp in ("wallpaper.png", "wallpaper.svg"):
    src = os.path.join("assets", wp)
    dst = os.path.join("disk", "system", wp)
    if os.path.isfile(src):
        shutil.copy2(src, dst)
    elif os.path.isfile(dst):
        os.remove(dst)

from datetime import datetime
now_local = datetime.now().astimezone()
tz_off = int(now_local.utcoffset().total_seconds()) if now_local.utcoffset() else 0
raw_tz = now_local.tzname() or "UTC"
tz_abbr = "".join(w[0] for w in raw_tz.split() if w)[:8] if " " in raw_tz else raw_tz[:8]
os.makedirs("kernel/include", exist_ok=True)
with open("kernel/include/host_tz.h", "w", newline="\n") as hf:
    hf.write(f"#pragma once\n#define SONION_DEFAULT_TZ_OFFSET {tz_off}\n#define SONION_DEFAULT_TZ_NAME \"{tz_abbr}\"\n")
import struct
def _pkg_len(payload_len):
    n = payload_len + 1
    if n < 64: return bytes([n])
    n = payload_len + 2
    return bytes([0x40 | (n & 0x0F), (n >> 4) & 0xFF])
def _aml_int(v):
    if v == 0: return b"\x00"
    if v == 1: return b"\x01"
    if v <= 0xFF: return bytes([0x0A, v])
    if v <= 0xFFFF: return b"\x0B" + struct.pack("<H", v)
    return b"\x0C" + struct.pack("<I", v)
def _aml_pkg(vals):
    inner = bytes([len(vals)]) + b"".join(_aml_int(v) for v in vals)
    return b"\x12" + _pkg_len(len(inner)) + inner
def _aml_method(name4, body):
    inner = name4.encode("ascii")[:4] + b"\x00" + body
    return b"\x14" + _pkg_len(len(inner)) + inner
def build_battery_ssdt():
    hid = b"\x08_HID\x0DPNP0C0A\x00"
    sta = _aml_method("_STA", b"\xA4\x0A\x1F")
    bif = _aml_method("_BIF", b"\xA4" + _aml_pkg([1, 5200, 5000, 1, 11400, 500, 200, 50, 50]))
    bst = _aml_method("_BST", b"\xA4" + _aml_pkg([2, 1200, 3900, 11850]))
    dev_inner = b"BAT0" + hid + sta + bif + bst
    dev = b"\x5B\x82" + _pkg_len(len(dev_inner)) + dev_inner
    sb_inner = b"\\_SB_" + dev
    sb = b"\x10" + _pkg_len(len(sb_inner)) + sb_inner
    total = 36 + len(sb)
    hdr = bytearray(struct.pack("<4sIBB6s8sI4sI", b"SSDT", total, 2, 0, b"SONION", b"SONBAT01", 1, b"INTL", 0x20240101))
    raw = bytes(hdr) + sb
    hdr[9] = (-sum(raw)) & 0xFF
    os.makedirs("build", exist_ok=True)
    with open("build/battery.aml", "wb") as bf:
        bf.write(bytes(hdr) + sb)
build_battery_ssdt()
print(f"[ASSETS] Synced icons, {len(found)} fonts ({', '.join(sorted(found.keys()))}), and wallpaper -> disk/system/")