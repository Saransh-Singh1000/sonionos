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

print(f"[ASSETS] Synced icons, {len(found)} fonts ({', '.join(sorted(found.keys()))}), and wallpaper -> disk/system/")