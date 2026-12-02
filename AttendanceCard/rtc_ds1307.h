/***************************************************************************//**
 * @file rtc_ds1307.h
 * @brief Driver TinyRTC (DS1307) qua I2C, có cấu hình thanh ghi và kiểm tra lỗi.
 *
 * Thanh ghi DS1307 (địa chỉ I2C 0x68), dữ liệu dạng BCD:
 *   0x00 giây (bit7 = CH: 1 là dao động đang dừng)   0x04 ngày
 *   0x01 phút                                         0x05 tháng
 *   0x02 giờ (bit6 = 12h/24h)                         0x06 năm (00-99)
 *   0x03 thứ (1-7)                                    0x07 điều khiển (SQW/OUT)
 ******************************************************************************/
#ifndef RTC_DS1307_H
#define RTC_DS1307_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uint8_t year;     // 0..99 (nhị phân, hiểu là 2000 + year)
  uint8_t month;    // 1..12
  uint8_t day;      // 1..31
  uint8_t hour;     // 0..23
  uint8_t minute;   // 0..59
  uint8_t second;   // 0..59
} rtc_time_t;

typedef enum {
  RTC_OK = 0,
  RTC_ERR_I2C,        // không có ACK hoặc bus lỗi
  RTC_ERR_HALTED,     // dao động dừng (CH = 1), thời gian không tin cậy
  RTC_ERR_RANGE       // giá trị ngoài phạm vi (ví dụ mất pin)
} rtc_result_t;

// Khởi động DS1307: bật dao động nếu đang dừng và nạp thời gian mặc định (thời điểm biên dịch).
rtc_result_t rtc_init(void);

// Đọc thời gian. Có thử lại 1 lần sau khi giải phóng bus nếu I2C lỗi.
rtc_result_t rtc_read(rtc_time_t *t);

// Đặt thời gian (kiểm tra phạm vi trước khi ghi, và đọc lại để xác nhận).
rtc_result_t rtc_set(const rtc_time_t *t);

// Tiện ích (kiểm thử được trên PC)
uint8_t rtc_bin_to_bcd(uint8_t v);
uint8_t rtc_bcd_to_bin(uint8_t v);
bool    rtc_time_valid(const rtc_time_t *t);

#ifdef __cplusplus
}
#endif

#endif // RTC_DS1307_H
