"""Renders docs/banner.png from docs/branding/banner.svg, and docs/launcher_banner.png
(1800 x 192, twice its 900 x 96 size) from docs/branding/launcher_banner.svg, and the launcher's
icon src/launcher/sbm_launcher.ico (256, 48, 32, 24 and 16 px) from docs/branding/launcher_icon.svg
on a transparent background.

Draws the SVG at 2560 x 640 (twice its 1280 x 320 size, sharp on high-resolution screens) with
Microsoft Edge (headless). The lettering uses the project's own bundled fonts, loaded from
dist/fonts with @font-face, so no internet connection is needed: Soulbringer Uncial (title) and
Soulbringer Text (tagline), both SIL Open Font License.
Needs Windows, Microsoft Edge, Python 3 and Pillow (pip install pillow).

Run from the repository folder:  python tools/render_branding.py
(the work files go to build/branding-render)
"""
import os
import subprocess
import time

from PIL import Image

root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
work = os.path.join(root, "build", "branding-render")
branding = os.path.join(root, "docs", "branding")
fonts = os.path.join(root, "dist", "fonts")
os.makedirs(work, exist_ok=True)
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"

FACES = (("Soulbringer Uncial", "SoulbringerUncial-Regular.ttf"),
         ("Soulbringer Text", "SoulbringerText-Regular.ttf"))


def file_url(path):
    return "file:///" + path.replace("\\", "/")


def render(svg_path, width, height, png_path, transparent=False):
    svg = open(svg_path, encoding="utf-8").read()
    face_css = "".join("@font-face{font-family:'%s';src:url('%s') format('truetype');font-display:block}"
                       % (name, file_url(os.path.join(fonts, f))) for name, f in FACES)
    # make sure the fonts are loaded before the screenshot: use each once in hidden text
    probe = "".join('<span style="font-family:\'%s\'">Aa</span>' % name for name, _ in FACES)
    page = os.path.join(work, "page_%dx%d.html" % (width, height))
    with open(page, "w", encoding="utf-8") as f:
        f.write('<!doctype html><html><head><meta charset="utf-8"><style>%s'
                'html,body{margin:0;padding:0;background:%s;overflow:hidden}'
                'svg{display:block;width:%dpx;height:%dpx}'
                '#probe{position:absolute;left:-9999px}</style></head>'
                '<body><div id="probe">%s</div>%s</body></html>'
                % (face_css, "transparent" if transparent else "#000", width, height, probe, svg))
    profile = os.path.join(work, "edge-profile")
    if os.path.exists(png_path):
        os.remove(png_path)
    # (Edge's launcher returns at once; the headless browser writes the screenshot a little later)
    subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run",
                    "--allow-file-access-from-files", "--user-data-dir=" + profile,
                    "--force-device-scale-factor=1"] + (["--default-background-color=00000000"] if transparent else []) + [ "--window-size=%d,%d" % (width, height),
                    "--virtual-time-budget=10000", "--screenshot=" + png_path, file_url(page)],
                   check=True, capture_output=True, timeout=120)
    last, stable = -1, 0
    for _ in range(600):
        time.sleep(0.1)
        size = os.path.getsize(png_path) if os.path.exists(png_path) else -1
        stable = stable + 1 if size > 0 and size == last else 0
        last = size
        if stable >= 5:
            break
    else:
        raise RuntimeError("no screenshot: " + png_path)
    img = Image.open(png_path).convert("RGBA" if transparent else "RGB")
    if img.size != (width, height):
        img = img.crop((0, 0, width, height))
    img.save(png_path, optimize=True)
    return img


if __name__ == "__main__":
    out = os.path.join(root, "docs", "banner.png")
    img = render(os.path.join(branding, "banner.svg"), 2560, 640, out)
    print("wrote", out, img.size, os.path.getsize(out), "bytes")
    out = os.path.join(root, "docs", "launcher_banner.png")
    img = render(os.path.join(branding, "launcher_banner.svg"), 1800, 192, out)
    print("wrote", out, img.size, os.path.getsize(out), "bytes")
    png = os.path.join(work, "launcher_icon.png")
    img = render(os.path.join(branding, "launcher_icon.svg"), 256, 256, png, transparent=True)
    out = os.path.join(root, "src", "launcher", "sbm_launcher.ico")
    img.save(out, sizes=[(256, 256), (48, 48), (32, 32), (24, 24), (16, 16)])
    print("wrote", out, os.path.getsize(out), "bytes")
