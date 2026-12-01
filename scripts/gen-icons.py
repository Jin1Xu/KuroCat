#!/usr/bin/env python3
"""Regenerate every KuroCat app / site icon from the shared vector drawing.

Source of truth: assets/readme/source/catart.py (headphone cat).
Outputs:
  assets/brand/kurocat-icon.svg           full-bleed master SVG
  Resources/AppIcon.icns                  macOS (tile inset like the system grid)
  windows/kurocat.ico                     Windows exe icon (resource.rc)
  linux/kurocat.svg                       Linux desktop / hicolor icon
  homepage/assets/favicon.svg, favicon-48.png, favicon-192.png,
  homepage/assets/apple-touch-icon.png, homepage/favicon.ico
  homepage/assets/og-cover.png (zh) / og-cover-en.png  1200x630 share cards (hero.py og mode)

Rasterising needs Pillow and a headless Chromium (chromium / google-chrome).
Usage: python3 scripts/gen-icons.py
"""
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "assets", "readme", "source"))
import catart  # noqa: E402
from PIL import Image  # noqa: E402


def write(rel, text):
    path = os.path.join(ROOT, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    return path


def rasterise(svg_text, size, out_png, height=None):
    height = height or size
    browser = shutil.which("chromium") or shutil.which("google-chrome") or shutil.which("chrome")
    if not browser:
        sys.exit("gen-icons: Chromium is required to rasterise the SVG")
    with tempfile.TemporaryDirectory() as tmp:
        svg = os.path.join(tmp, "icon.svg")
        html = os.path.join(tmp, "icon.html")
        with open(svg, "w", encoding="utf-8") as f:
            f.write(svg_text)
        with open(html, "w", encoding="utf-8") as f:
            f.write(f"<html><body style='margin:0;background:transparent'>"
                    f"<img src='icon.svg' style='width:{size}px;height:{height}px;display:block'></body></html>")
        subprocess.run([browser, "--headless=new", "--no-sandbox", "--disable-gpu", "--hide-scrollbars",
                        "--allow-file-access-from-files", "--force-device-scale-factor=1",
                        "--default-background-color=00000000", f"--window-size={size},{height}",
                        f"--screenshot={out_png}", f"file://{html}"],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def main():
    full = catart.icon_svg(full_bleed=True, size=1024)
    inset = catart.icon_svg(full_bleed=False, size=1024)
    write("assets/brand/kurocat-icon.svg", full)
    write("linux/kurocat.svg", full)
    write("homepage/assets/favicon.svg", full)

    with tempfile.TemporaryDirectory() as tmp:
        full_png = os.path.join(tmp, "full.png")
        inset_png = os.path.join(tmp, "inset.png")
        rasterise(full, 1024, full_png)
        rasterise(inset, 1024, inset_png)
        full_im = Image.open(full_png).convert("RGBA")
        inset_im = Image.open(inset_png).convert("RGBA")

        inset_im.save(os.path.join(ROOT, "Resources", "AppIcon.icns"),
                      sizes=[(16, 16), (32, 32), (64, 64), (128, 128), (256, 256), (512, 512), (1024, 1024)])
        full_im.save(os.path.join(ROOT, "windows", "kurocat.ico"),
                     sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (256, 256)])  # 256 keeps Explorer large icons sharp
        for name, size in (("favicon-48.png", 48), ("favicon-192.png", 192), ("apple-touch-icon.png", 180)):
            full_im.resize((size, size), Image.LANCZOS).save(os.path.join(ROOT, "homepage", "assets", name))
        full_im.save(os.path.join(ROOT, "homepage", "favicon.ico"), sizes=[(16, 16), (32, 32), (48, 48)])

        hero = os.path.join(ROOT, "assets", "readme", "source", "hero.py")
        for lang, name in (("zh", "og-cover.png"), ("en", "og-cover-en.png")):
            og_svg = os.path.join(tmp, f"og-{lang}.svg")
            subprocess.run([sys.executable, hero, lang, og_svg, "og"], check=True)
            with open(og_svg, encoding="utf-8") as f:
                og_text = f.read()
            og_png = os.path.join(tmp, f"og-{lang}.png")
            rasterise(og_text, 1200, og_png, 630)
            Image.open(og_png).convert("RGB").save(os.path.join(ROOT, "homepage", "assets", name), optimize=True)
    print("gen-icons: done")


if __name__ == "__main__":
    main()
