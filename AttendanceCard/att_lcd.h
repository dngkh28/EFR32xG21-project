/***************************************************************************//**
 * @file att_lcd.h
 * @brief Hiển thị lên LCD của mainboard (Memory LCD 128x128) bằng GLIB.
 *
 * Cần các component: GLIB Graphics Library, GLIB driver for Memory LCD,
 * Monochrome Sharp Memory LCD, và bật SL_BOARD_ENABLE_DISPLAY trong Board Control.
 * Nếu chưa cài các component này, các hàm bên dưới là hàm rỗng và project vẫn biên dịch được.
 ******************************************************************************/
#ifndef ATT_LCD_H
#define ATT_LCD_H

#include <stdint.h>
#include <stdbool.h>
#include "att_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  bool     uid_valid;
  uint8_t  uid_len;
  uint8_t  uid[7];
  uint16_t scans;       // số lần quẹt thẻ từ lúc khởi động
  bool     rtc_valid;
  uint8_t  year, month, day, hour, minute, second;
  uint8_t  status;      // ATT_ST_*
  att_cfg_t cfg;        // để hiện chu kỳ đọc, bộ lọc, chu kỳ quảng bá
} att_view_t;

bool att_lcd_init(void);
void att_lcd_update(const att_view_t *v);

#ifdef __cplusplus
}
#endif

#endif // ATT_LCD_H
