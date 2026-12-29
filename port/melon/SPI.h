#pragma once
#include "SPI_Firmware.h"
namespace melonDS {
u16 CRC16(const u8* data, u32 len, u32 start);
}
