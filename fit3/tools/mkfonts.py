"""Sinh phong chu cho app NavHUD tren Galaxy Fit3 (dung mkfont.py cua fit3-toolkit).

    python3 -I tools/mkfonts.py <fit3-toolkit> <Roboto-Medium.ttf> <thu muc ra>

Hai phong: FONT_NUM (chi chu so va dau, co lon, cho khoang cach) va FONT_TXT (ASCII + tieng Viet co dau, cho ten duong va cac dong chu).
Phong Roboto cua vong chi co ASCII (docs/details.md muc 8), nen chu co dau phai mang theo trong app."""
import os, sys
toolkit, ttf, out = sys.argv[1:4]
sys.path.insert(0, os.path.join(toolkit, "src/assets"))
import mkfont

VI = "àáảãạăắằẳẵặâấầẩẫậđèéẻẽẹêếềểễệìíỉĩịòóỏõọôốồổỗộơớờởỡợùúủũụưứừửữựỳýỷỹỵ"
VI = VI + VI.upper()
NUM_SIZE = int(os.environ.get("NUM_SIZE", "100")); TXT_SIZE = int(os.environ.get("TXT_SIZE", "26")); BPP = int(os.environ.get("BPP", "2"))

def make(name, size, chars):
    cps = sorted({ord(c) for c in chars}); have = mkfont.ttf_codepoints(ttf)
    missing = [chr(c) for c in cps if c not in have]
    if missing: raise SystemExit("font thieu: %r" % missing)
    asc, desc, gl = mkfont.render(ttf, size, cps, BPP); bitmap = bytearray(b"\0"); idx = [0]
    for g in gl[1:]:                                    # giong mkfont.build
        b = mkfont.pack(g["px"], BPP); idx.append(len(bitmap) if b else 0); bitmap += b
    f = dict(size=size, bpp=BPP, ascent=asc, descent=desc, cps=cps, glyphs=gl, bitmap_index=idx, bitmap=bytes(bitmap), cmaps=mkfont.plan_cmaps(cps))
    path = os.path.join(out, name.lower() + ".h"); open(path, "w").write(mkfont.emit(f, name))
    print("%s: %d px, %d glyph, bitmap %d byte -> %s" % (name, size, len(gl) - 1, len(bitmap), path))

os.makedirs(out, exist_ok=True)
make("NUM", NUM_SIZE, "0123456789,.")
# ASCII tru cac ky hieu khong gap trong ten duong / mo ta cua Google Maps (# $ * < = > @ [ \ ] ^ _ ` { | } ~): tiet kiem cho trong 32 KB
ASCII = "".join(chr(i) for i in range(0x20, 0x7f) if chr(i) not in "#$*<=>@[\\]^_`{|}~")
make("TXT", TXT_SIZE, ASCII + VI + "·–…°\u00a0")
