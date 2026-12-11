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
# So lon cho khoang cach: lay nguyen font chu so cao 28 diem co san trong u8g2
NUM_FONT=u8g2_font_logisoso28_tn

"$BDFCONV" -b 0 -f 1 -m "$VN"  -n hud_font_small -o "$TMP/small.c" "$HERE/bdf/6x13.bdf"       >/dev/null
"$BDFCONV" -b 0 -f 1 -m "$VN"  -n hud_font_road  -o "$TMP/road.c"  "$HERE/bdf/t0-16b-uni.bdf" >/dev/null
LC_ALL=C sed -n "/^const uint8_t $NUM_FONT\[/,/\";[[:space:]]*\$/p" "$TOOLS/u8g2/csrc/u8g2_fonts.c" \
  | LC_ALL=C sed "s/$NUM_FONT/hud_font_num/" > "$TMP/num.c"
grep -q hud_font_num "$TMP/num.c" || { echo "khong thay $NUM_FONT trong u8g2"; exit 1; }

{
  echo '/* TU DONG TAO boi fonts/gen_fonts.sh - khong sua tay.'
  echo ' * hud_font_small: misc-fixed 6x13 (public domain)'
  echo ' * hud_font_road : UW ttyp0 16 dam (giay phep ttyp0, tuong tu MIT)'
  echo ' * hud_font_num  : Logisoso 28, tu u8g2 (SIL Open Font License 1.1) */'
  echo '#include "hud_fonts.h"'
  for f in small road num; do
    LC_ALL=C sed -e 's/U8G2_FONT_SECTION("[^"]*")//' -e 's/^const uint8_t/const uint8_t/' "$TMP/$f.c" | LC_ALL=C grep -v '^#include'
  done
} > "$OUT"
rm -rf "$TMP"
grep -c . "$OUT" >/dev/null && echo "da tao $OUT"
