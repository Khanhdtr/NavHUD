"""build.py: build app/navhud.c thanh navhud.f3x (file cai len Galaxy Fit3 qua app Android cua fit3-toolkit).

    python3 -I tools/build.py <thu muc fit3-toolkit> [file ra, mac dinh build/navhud.f3x]

Can: arm-none-eabi-gcc tren PATH, numpy va Pillow trong Python dang chay (venv cua toolkit), phong da sinh trong app/gen (tools/mkfonts.py).
Bieu tuong 64 x 64 (app/icon.png) duoc ve neu chua co."""
import os, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
toolkit = os.path.abspath(sys.argv[1]); out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build", "navhud.f3x")
for d in ("src/f3x", "src/watch", "src/assets"): sys.path.insert(0, os.path.join(toolkit, d))
import f3x
from build_f3x import png_icon

APP = os.path.join(ROOT, "app"); SRC = os.path.join(APP, "navhud.c"); ICON = os.path.join(APP, "icon.png")

def draw_icon(path):
    """mui ten re phai, trang tren nen trong suot (hinh ve cua rieng du an)"""
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (256, 256), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((8, 8, 248, 248), radius=56, fill=(30, 100, 220, 255))
    d.line([(84, 212), (84, 112), (150, 112)], fill=(255, 255, 255, 255), width=30, joint="curve")
    d.polygon([(140, 64), (212, 112), (140, 160)], fill=(255, 255, 255, 255))
    im.resize((64, 64), Image.LANCZOS).save(path)

if not os.path.exists(ICON): draw_icon(ICON)
for h in ("num.h", "txt.h"):
    if not os.path.exists(os.path.join(APP, "gen", h)): sys.exit("thieu app/gen/%s: chay tools/mkfonts.py truoc" % h)
wd = tempfile.mkdtemp(prefix="navhud_")
image, off, rel = f3x.compile_app(SRC, wd, [APP])
data = f3x.pack("NavHUD", image, off, rel, png_icon(ICON))
os.makedirs(os.path.dirname(out), exist_ok=True); open(out, "wb").write(data)
print("wrote %s: %d bytes (image %d of %d, %d relocations)" % (out, len(data), len(image), f3x.MAX_IMAGE, len(rel)))
