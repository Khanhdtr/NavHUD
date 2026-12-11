#!/bin/sh
# Tao font cho OLED tu cac file BDF trong fonts/bdf bang cong cu bdfconv cua u8g2
# (bdfconv duoc dung boi scripts/setup_tools.sh).
# Chay lai khi can doi font. Ket qua: firmware/core/hud_fonts.c
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$HERE/../../tools"
BDFCONV="$TOOLS/fonts/bdfconv"
OUT="$HERE/../core/hud_fonts.c"
TMP="$(mktemp -d)"

# ASCII + dau cham giua + chu tieng Viet (Latin-1, Latin Extended-A/B, Latin Extended Additional)
VN='32-126,$b0,$b7,$c0-$c3,$c8-$ca,$cc-$cd,$d2-$d5,$d9-$da,$dd,$e0-$e3,$e8-$ea,$ec-$ed,$f2-$f5,$f9-$fa,$fd,$102-$103,$110-$111,$128-$129,$168-$169,$1a0-$1a1,$1af-$1b0,$1ea0-$1ef9'
# So lon cho khoang cach
NUM='32,44,46,48-57'

"$BDFCONV" -b 0 -f 1 -m "$VN"  -n hud_font_small -o "$TMP/small.c" "$HERE/bdf/6x13.bdf"       >/dev/null
"$BDFCONV" -b 0 -f 1 -m "$VN"  -n hud_font_road  -o "$TMP/road.c"  "$HERE/bdf/t0-16b-uni.bdf" >/dev/null
"$BDFCONV" -b 0 -f 1 -m "$NUM" -n hud_font_num   -o "$TMP/num.c"   "$HERE/bdf/helvB18.bdf"    >/dev/null

{
  echo '/* TU DONG TAO boi fonts/gen_fonts.sh - khong sua tay.'
  echo ' * hud_font_small: misc-fixed 6x13 (public domain)'
  echo ' * hud_font_road : UW ttyp0 16 dam (giay phep ttyp0, tuong tu MIT)'
  echo ' * hud_font_num  : Adobe Helvetica Bold 18 (giay phep Adobe/X11) */'
  echo '#include "hud_fonts.h"'
  for f in small road num; do
    sed -e 's/U8G2_FONT_SECTION("[^"]*")//' -e 's/^const uint8_t/const uint8_t/' "$TMP/$f.c" | grep -v '^#include'
  done
} > "$OUT"
rm -rf "$TMP"
grep -c . "$OUT" >/dev/null && echo "da tao $OUT"
