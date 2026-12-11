"""Gop nhieu tep .hex thanh mot (SoftDevice + firmware). Bao loi neu hai tep de len nhau."""
import sys
from intelhex import IntelHex

*inputs, out = sys.argv[1:]
merged = IntelHex()
for f in inputs:
    ih = IntelHex(f)
    ih.start_addr = None
    merged.merge(ih, overlap="error")
merged.write_hex_file(out)
segs = ", ".join("0x%05X-0x%05X" % (a, b - 1) for a, b in merged.segments())
print("  HEX %s  (%s)" % (out, segs))
