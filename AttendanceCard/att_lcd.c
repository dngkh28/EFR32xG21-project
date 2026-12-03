/***************************************************************************//**
 * @file att_lcd.c
 ******************************************************************************/
#include <stdio.h>
#include <string.h>
#include "sl_component_catalog.h"
#include "att_lcd.h"

#if defined(SL_CATALOG_GLIB_PRESENT) && defined(SL_CATALOG_DMD_MEMLCD_PRESENT)

#include "em_types.h"
#include "glib.h"
#include "dmd.h"

#define LCD_X        2
#define LCD_Y0       4
#define LCD_LINE_H   14

static GLIB_Context_t ctx;
static bool lcd_ok = false;

bool att_lcd_init(void)
{
  if (DMD_init(0) != DMD_OK) {
    return false;
  }
  if (GLIB_contextInit(&ctx) != GLIB_OK) {
    return false;
  }
  ctx.backgroundColor = White;
  ctx.foregroundColor = Black;
  GLIB_setFont(&ctx, (GLIB_Font_t *)&GLIB_FontNarrow6x8);
  lcd_ok = true;
  return true;
}

static void put_line(uint8_t row, const char *s)
{
  GLIB_drawString(&ctx, s, strlen(s), LCD_X, LCD_Y0 + row * LCD_LINE_H, 0);
}

void att_lcd_update(const att_view_t *v)
{
  char line[24];

  if (!lcd_ok) {
    return;
  }
  GLIB_clear(&ctx);

  put_line(0, "ATT-01 RFID+RTC");

  if (!(v->cfg.info_mask & ATT_INFO_UID)) {
    snprintf(line, sizeof(line), "UID: ---");
  } else if (v->uid_valid) {
    char hex[16] = "";
    for (uint8_t i = 0; i < v->uid_len && i < 7; i++) {
      snprintf(&hex[i * 2], 3, "%02X", v->uid[i]);
    }
    snprintf(line, sizeof(line), "UID:%s", hex);
  } else if (v->status & ATT_ST_RFID_OK) {
    snprintf(line, sizeof(line), "Quet the...");
  } else {
    snprintf(line, sizeof(line), "RFID: ERR");
  }
  put_line(1, line);
  snprintf(line, sizeof(line), "Quet: %u lan", v->scans);
  put_line(2, line);

  if (!(v->cfg.info_mask & ATT_INFO_TIME)) {
    snprintf(line, sizeof(line), "Time: ---");
  } else if (v->rtc_valid) {
    snprintf(line, sizeof(line), "%02u:%02u:%02u", v->hour, v->minute, v->second);
  } else {
    snprintf(line, sizeof(line), "Time: ERR");
  }
  put_line(3, line);

  if (v->rtc_valid && (v->cfg.info_mask & ATT_INFO_TIME)) {
    snprintf(line, sizeof(line), "%02u/%02u/20%02u", v->day, v->month, v->year);
    put_line(4, line);
  }

  snprintf(line, sizeof(line), "Chong lap: %u s", v->cfg.period_s);
  put_line(5, line);
  snprintf(line, sizeof(line), "BLE adv: %u ms", v->cfg.adv_ms);
  put_line(6, line);

  snprintf(line, sizeof(line), "RFID:%s RTC:%s",
           (v->status & ATT_ST_RFID_OK) ? "OK" : "ERR",
           (v->status & ATT_ST_RTC_OK) ? "OK" : "ERR");
  put_line(7, line);

  DMD_updateDisplay();
}

#else   // chưa cài component LCD: hàm rỗng

bool att_lcd_init(void)
{
  return false;
}

void att_lcd_update(const att_view_t *v)
{
  (void)v;
}

#endif
