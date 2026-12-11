/* NavHUD - phan vung bo nho cho nRF51822 ban 256 KB flash / 16 KB RAM (QFAA) + SoftDevice S130 v2.0.1.
 *
 *   Flash 0x00000..0x1AFFF : MBR + SoftDevice (108 KB)
 *         0x1B000..0x3FFFF : firmware nay (148 KB)
 *   RAM   0x20000000..0x20001FE7 : SoftDevice
 *         0x20001FE8..0x20003FFF : firmware nay (8216 byte)
 * Ban chip 32 KB RAM (QFAC) van chay duoc voi cau hinh nay, chi la khong dung het RAM.
 */
SEARCH_DIR(.)
GROUP(-lgcc -lc -lnosys)

MEMORY
{
  FLASH (rx) : ORIGIN = 0x1b000, LENGTH = 0x25000
  RAM (rwx) :  ORIGIN = 0x20001fe8, LENGTH = 0x2018
}

SECTIONS
{
  /* Vung khong bi khoi tao lai khi reset: giu ma loi qua lan reset mem */
  .noinit (NOLOAD) :
  {
    . = ALIGN(4);
    KEEP(*(.noinit*))
    . = ALIGN(4);
  } > RAM
} INSERT AFTER .bss;

INCLUDE "nrf5x_common.ld"
