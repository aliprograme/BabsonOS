#include "rtc.h"
#include "util.h"

#define CMOS_ADDRESS 0x70
#define CMOS_DATA    0x71

static uint8_t rtcReadRegister(uint8_t reg)
{
    outPortB(CMOS_ADDRESS, reg);
    return inPortB(CMOS_DATA);
}

static int rtcIsUpdating(void)
{
    // Check Status Register A
    outPortB(CMOS_ADDRESS, 0x0A);
    // Bit 7 is set if an update is currently in progress
    return (inPortB(CMOS_DATA) & 0x80);
}

static uint8_t bcdToBin(uint8_t val)
{
    return (val & 0x0F) + ((val / 16) * 10);
}

void rtcRead(RTC_Time* t)
{
    // Wait until the RTC is safe to read
    while (rtcIsUpdating());

    t->second = bcdToBin(rtcReadRegister(0x00));
    t->minute = bcdToBin(rtcReadRegister(0x02));
    t->hour   = bcdToBin(rtcReadRegister(0x04));
    t->day    = bcdToBin(rtcReadRegister(0x07));
    t->month  = bcdToBin(rtcReadRegister(0x08));
    t->year   = bcdToBin(rtcReadRegister(0x09)) + 2000;
}