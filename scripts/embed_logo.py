import os
import sys
import shutil
import subprocess

CANDIDATES = [
    os.path.join("assets", "logo.png"),
    os.path.join("assets", "logo.jpg"),
    os.path.join("assets", "logo.bmp"),
    os.path.join("assets", "logo.tga"),
]
OUT_HDR = os.path.join("kernel", "include", "boot_logo_data.h")
TITLE_PNG = os.path.join("build", "boot_title.png")
TITLE_SVG = os.path.join("build", "boot_title.svg")

src = next((p for p in CANDIDATES if os.path.exists(p)), None)
if not src:
    print("[ERROR] Place your logo at assets/logo.png first!")
    sys.exit(1)

os.makedirs("build", exist_ok=True)

# Generate the SonionOS wordmark on systems with librsvg.
rsvg = shutil.which("rsvg-convert")
if rsvg:
    svg = """<svg xmlns="http://www.w3.org/2000/svg" width="520" height="112">
      <defs>
        <linearGradient id="g" x1="0" y1="0" x2="1" y2="0">
          <stop offset="0" stop-color="#38bdf8"/>
          <stop offset="0.5" stop-color="#a78bfa"/>
          <stop offset="1" stop-color="#22d3ee"/>
        </linearGradient>
      </defs>
      <text x="260" y="79" text-anchor="middle"
            font-family="sans-serif" font-size="68" font-weight="700"
            letter-spacing="2" fill="url(#g)">sonionOS</text>
    </svg>"""
    with open(TITLE_SVG, "w", encoding="utf-8") as f:
        f.write(svg)
    subprocess.run(
        [rsvg, "-w", "520", "-h", "112", TITLE_SVG, "-o", TITLE_PNG],
        check=True
    )

elif os.name == "nt":
    ps = (
        'Add-Type -AssemblyName System.Drawing; '
        '$bmp = New-Object System.Drawing.Bitmap(520, 112, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb); '
        '$g = [System.Drawing.Graphics]::FromImage($bmp); '
        '$g.Clear([System.Drawing.Color]::Transparent); '
        '$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit; '
        '$font = New-Object System.Drawing.Font("Segoe UI", 48, [System.Drawing.FontStyle]::Bold); '
        '$brush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 56, 189, 248)); '
        '$sf = New-Object System.Drawing.StringFormat; '
        '$sf.Alignment = [System.Drawing.StringAlignment]::Center; '
        '$sf.LineAlignment = [System.Drawing.StringAlignment]::Center; '
        '$rect = New-Object System.Drawing.RectangleF(0, 0, 520, 112); '
        '$g.DrawString("sonionOS", $font, $brush, $rect, $sf); '
        '$bmp.Save("build\\boot_title.png", [System.Drawing.Imaging.ImageFormat]::Png); '
        '$g.Dispose(); $bmp.Dispose()'
    )
    subprocess.run(["powershell", "-NoProfile", "-Command", ps], check=True)

else:
    print("[WARN] No rsvg-convert found; building without the title image.")

with open(src, "rb") as f:
    logo_bytes = f.read()

title_bytes = b""
if os.path.exists(TITLE_PNG):
    with open(TITLE_PNG, "rb") as f:
        title_bytes = f.read()

def write_arr(out, name, data):
    out.write(f"static const uint8_t {name}[{len(data)}] = {{\n")
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i:i+16])
        out.write(f"    {chunk},\n")
    out.write("};\n")

os.makedirs(os.path.dirname(OUT_HDR), exist_ok=True)
with open(OUT_HDR, "w", encoding="ascii") as out:
    out.write("#ifndef BOOT_LOGO_DATA_H\n#define BOOT_LOGO_DATA_H\n#include <stdint.h>\n")
    write_arr(out, "boot_logo_data", logo_bytes)
    if title_bytes:
        out.write("#define BOOT_TITLE_DATA_AVAILABLE 1\n")
        write_arr(out, "boot_title_data", title_bytes)
    out.write("#endif\n")

print(f"[SPLASH] Embedded logo ({len(logo_bytes)} bytes)")
print(f"[SPLASH] Embedded title ({len(title_bytes)} bytes)")
print(f"[SPLASH] Generated {OUT_HDR}")
