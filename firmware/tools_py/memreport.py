"""In bao cao dung luong flash / RAM cua firmware so voi gioi han chip nRF51822 QFAA."""
import subprocess
import sys

elf, nm, size = sys.argv[1:4]
FLASH_APP, RAM_APP = 0x25000, 0x2018
text, data, bss = (int(x) for x in subprocess.check_output([size, elf], text=True).splitlines()[1].split()[:3])
sym = {}
for line in subprocess.check_output([nm, elf], text=True).splitlines():
    p = line.split()
    if len(p) == 3:
        sym[p[2]] = int(p[0], 16)
stack = sym["__StackTop"] - sym["__StackLimit"]
static = sym["__HeapLimit"] - 0x20001FE8
flash = text + data
print("  Flash: %6d / %d byte (%.0f%%), con trong %d" % (flash, FLASH_APP, 100.0 * flash / FLASH_APP, FLASH_APP - flash))
print("  RAM  : bien tinh %d + ngan xep %d = %d / %d byte, du %d" %
      (static, stack, static + stack, RAM_APP, RAM_APP - static - stack))
