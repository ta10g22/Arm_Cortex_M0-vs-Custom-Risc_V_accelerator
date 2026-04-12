MEMORY
{
  FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 0x10000
  RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 0xFC00
}

INCLUDE "../../IP/arm_m0/software/common/scripts/sections.ld"
