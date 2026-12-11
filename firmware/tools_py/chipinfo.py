"""Doc thong tin chip nRF51 qua mach nap SWD (pyOCD) va doi chieu voi yeu cau cua firmware.
Chay:  tools/venv/bin/python firmware/tools_py/chipinfo.py"""
import sys

from pyocd.core.helpers import ConnectHelper

FICR = 0x10000000
# Bang ma phan cung theo du lieu cua du an OpenOCD (nrf5.c). Ma khong co trong bang van dung duoc,
# chi la khong tu ket luan duoc doi chip.
HWID = {
    0x001D: ("QFAA", 1), 0x0026: ("QFAB", 1), 0x0027: ("QFAB", 1), 0x0020: ("CEAA", 1), 0x002F: ("CEAA", 1),
    0x002A: ("QFAA", 2), 0x0044: ("QFAA", 2), 0x003C: ("QFAA", 2), 0x0057: ("QFAA", 2), 0x0058: ("QFAA", 2),
    0x004C: ("QFAB", 2), 0x0040: ("CEAA", 2), 0x0047: ("CEAA", 2), 0x004D: ("CEAA", 2),
    0x0072: ("QFAA", 3), 0x00D1: ("QFAA", 3), 0x008F: ("QFAA", 3), 0x007B: ("QFAB", 3),
    0x0083: ("QFAC", 3), 0x0084: ("QFAC", 3), 0x007D: ("CDAB", 3), 0x0079: ("CEAA", 3), 0x0087: ("CFAC", 3),
}

session = ConnectHelper.session_with_chosen_probe(blocking=False, return_first=True, target_override="nrf51",
                                                  options={"frequency": 1000000})
if session is None:
    print("Khong thay mach nap nao. Kiem tra cap USB va day SWDIO / SWCLK / GND / 3.3V.")
    sys.exit(2)

with session:
    t = session.target
    print("Mach nap   :", session.probe.description, session.probe.unique_id)
    page = t.read32(FICR + 0x010)
    pages = t.read32(FICR + 0x014)
    nblk = t.read32(FICR + 0x034)
    blk = t.read32(FICR + 0x038)
    hwid = t.read32(FICR + 0x05C) & 0xFFFF
    dev = (t.read32(FICR + 0x064) << 32) | t.read32(FICR + 0x060)
    addr = ((t.read32(FICR + 0x0A8) & 0xFFFF) << 32) | t.read32(FICR + 0x0A4)
    clenr0 = t.read32(0x10001000)
    xtal = t.read32(0x40000550) & 0xFF
    flash_kb = page * pages // 1024
    ram_kb = nblk * blk // 1024
    variant, rev = HWID.get(hwid, ("?", 0))
    print("Ma phan cung: 0x%04X  ->  nRF51822 %s, doi chip %s" % (hwid, variant, rev or "khong ro"))
    print("Flash      : %d KB" % flash_kb)
    print("RAM        : %d KB" % ram_kb)
    print("Ma thiet bi: %016X" % dev)
    print("Dia chi BLE: %012X (ngau nhien tinh)" % (addr | 0xC00000000000))
    print("Vung SoftDevice dang ghi trong chip (CLENR0): %s" % ("chua co" if clenr0 == 0xFFFFFFFF else "0x%X" % clenr0))
    print("Thanh ghi tan so thach anh hien tai: 0x%02X (0xFF = 16 MHz, 0x00 = 32 MHz)" % xtal)
    ok = True
    if flash_kb < 256:
        ok = False
        print("KHONG DAT: can 256 KB flash (SoftDevice 108 KB + firmware).")
    if ram_kb < 16:
        ok = False
        print("KHONG DAT: can it nhat 16 KB RAM.")
    if rev and rev < 3:
        ok = False
        print("KHONG DAT: SoftDevice S130 v2 chi chay tren chip doi 3.")
    if not rev:
        print("LUU Y: khong ro doi chip. Cu nap thu; neu khong phat Bluetooth thi kha nang la chip doi cu.")
    print("KET LUAN  :", "chip phu hop" if ok else "chip khong phu hop voi firmware nay")
