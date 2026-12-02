/***************************************************************************//**
 * @file rtc_ds1307.c
 * @brief Driver TinyRTC (DS1307). Chỉ phụ thuộc i2c_bb nên kiểm thử được trên PC bằng i2c giả.
 ******************************************************************************/
#include <string.h>
#include "rtc_ds1307.h"
#include "i2c_bb.h"
#include "att_hw.h"

#define REG_SEC      0x00
#define REG_CONTROL  0x07
#define CH_BIT       0x80   // clock halt, trong thanh ghi giây
#define MODE12_BIT   0x40   // bit chọn 12h trong thanh ghi giờ
#define PM_BIT       0x20

uint8_t rtc_bin_to_bcd(uint8_t v)
{
  return (uint8_t)(((v / 10) << 4) | (v % 10));
}

uint8_t rtc_bcd_to_bin(uint8_t v)
{
  return (uint8_t)(((v >> 4) * 10) + (v & 0x0F));
}

static bool bcd_ok(uint8_t v)
{
  return (v & 0x0F) <= 9 && (v >> 4) <= 9;
}

bool rtc_time_valid(const rtc_time_t *t)
{
  if (t->year > 99) {
    return false;
  }
  if (t->month < 1 || t->month > 12) {
    return false;
  }
  if (t->day < 1 || t->day > 31) {
    return false;
  }
  if (t->hour > 23 || t->minute > 59 || t->second > 59) {
    return false;
  }
  return true;
}

// Tên tháng trong __DATE__ ("Nov 29 2026")
static uint8_t month_from_name(const char *s)
{
  static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  for (uint8_t m = 0; m < 12; m++) {
    if (strncmp(s, &names[m * 3], 3) == 0) {
      return (uint8_t)(m + 1);
    }
  }
  return 1;
}

static void build_time(rtc_time_t *t)
{
  const char *d = __DATE__;   // "Mmm dd yyyy"
  const char *h = __TIME__;   // "hh:mm:ss"
  t->month = month_from_name(d);
  t->day = (uint8_t)(((d[4] == ' ') ? 0 : (d[4] - '0')) * 10 + (d[5] - '0'));
  t->year = (uint8_t)((d[9] - '0') * 10 + (d[10] - '0'));
  t->hour = (uint8_t)((h[0] - '0') * 10 + (h[1] - '0'));
  t->minute = (uint8_t)((h[3] - '0') * 10 + (h[4] - '0'));
  t->second = (uint8_t)((h[6] - '0') * 10 + (h[7] - '0'));
}

// Đọc 7 thanh ghi thời gian, có thử lại sau khi giải phóng bus
static bool read_regs(uint8_t r[7])
{
  if (i2c_bb_read_reg(ATT_DS1307_ADDR, REG_SEC, r, 7)) {
    return true;
  }
  i2c_bb_bus_recover();
  return i2c_bb_read_reg(ATT_DS1307_ADDR, REG_SEC, r, 7);
}

rtc_result_t rtc_read(rtc_time_t *t)
{
  uint8_t r[7];
  if (!read_regs(r)) {
    return RTC_ERR_I2C;
  }

  bool halted = (r[0] & CH_BIT) != 0;
  uint8_t sec = r[0] & 0x7F;
  uint8_t min = r[1] & 0x7F;
  uint8_t hr = r[2];

  uint8_t hour;
  if (hr & MODE12_BIT) {
    // Chế độ 12h: đổi sang 24h
    uint8_t h12 = hr & 0x1F;
    if (!bcd_ok(h12)) {
      return RTC_ERR_RANGE;
    }
    hour = rtc_bcd_to_bin(h12);
    if (hour < 1 || hour > 12) {
      return RTC_ERR_RANGE;
    }
    if (hour == 12) {
      hour = 0;
    }
    if (hr & PM_BIT) {
      hour += 12;
    }
  } else {
    uint8_t h24 = hr & 0x3F;
    if (!bcd_ok(h24)) {
      return RTC_ERR_RANGE;
    }
    hour = rtc_bcd_to_bin(h24);
  }

  if (!bcd_ok(sec) || !bcd_ok(min) || !bcd_ok(r[4]) || !bcd_ok(r[5]) || !bcd_ok(r[6])) {
    return RTC_ERR_RANGE;
  }

  t->second = rtc_bcd_to_bin(sec);
  t->minute = rtc_bcd_to_bin(min);
  t->hour = hour;
  t->day = rtc_bcd_to_bin(r[4]);
  t->month = rtc_bcd_to_bin(r[5]);
  t->year = rtc_bcd_to_bin(r[6]);

  if (!rtc_time_valid(t)) {
    return RTC_ERR_RANGE;
  }
  return halted ? RTC_ERR_HALTED : RTC_OK;
}

rtc_result_t rtc_set(const rtc_time_t *t)
{
  if (!rtc_time_valid(t)) {
    return RTC_ERR_RANGE;
  }

  uint8_t r[7];
  r[0] = rtc_bin_to_bcd(t->second) & 0x7F;      // CH = 0: bật dao động
  r[1] = rtc_bin_to_bcd(t->minute);
  r[2] = rtc_bin_to_bcd(t->hour) & 0x3F;        // chế độ 24h (bit6 = 0)
  r[3] = 1;                                      // thứ: không dùng, đặt 1
  r[4] = rtc_bin_to_bcd(t->day);
  r[5] = rtc_bin_to_bcd(t->month);
  r[6] = rtc_bin_to_bcd(t->year);

  if (!i2c_bb_write_reg(ATT_DS1307_ADDR, REG_SEC, r, 7)) {
    i2c_bb_bus_recover();
    if (!i2c_bb_write_reg(ATT_DS1307_ADDR, REG_SEC, r, 7)) {
      return RTC_ERR_I2C;
    }
  }

  // Đọc lại để xác nhận đã ghi (sai khác tối đa 1 giây vì đồng hồ vẫn chạy)
  rtc_time_t back;
  rtc_result_t res = rtc_read(&back);
  if (res != RTC_OK) {
    return res;
  }
  if (back.year != t->year || back.month != t->month || back.day != t->day) {
    return RTC_ERR_RANGE;
  }
  return RTC_OK;
}

rtc_result_t rtc_init(void)
{
  i2c_bb_init();

  rtc_time_t t;
  rtc_result_t res = rtc_read(&t);
  if (res == RTC_ERR_HALTED || res == RTC_ERR_RANGE) {
    // Mất pin hoặc lần chạy đầu: nạp thời gian lúc biên dịch và bật dao động
    rtc_time_t def;
    build_time(&def);
    res = rtc_set(&def);
  }

  // Thanh ghi điều khiển: tắt ngõ ra sóng vuông (SQWE = 0, OUT = 0)
  if (res == RTC_OK) {
    uint8_t ctrl = 0x00;
    (void)i2c_bb_write_reg(ATT_DS1307_ADDR, REG_CONTROL, &ctrl, 1);
  }
  return res;
}
