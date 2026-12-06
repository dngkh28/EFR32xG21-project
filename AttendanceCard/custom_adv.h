#ifndef _CUSTOM_ADV_H_
#define _CUSTOM_ADV_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "sl_bt_api.h"
#include "app_assert.h"

// Hằng số của gói quảng bá
#define FLAG         0x06     // LE General Discoverable, không hỗ trợ BR/EDR
#define COMPANY_ID   0x02FF   // company ID (ghi byte thấp trước: FF 02)
#define ADV_NAME     "ATT-01" // tên thiết bị (tối đa NAME_MAX_LENGTH ký tự)

// Tổng gói = 3 (Flags) + 16 (Manufacturer) + 2 + tên <= 31 -> tên tối đa 10 ký tự
#define NAME_MAX_LENGTH 10

// Cờ trạng thái (byte status)
#define STATUS_DHT_VALID    (1 << 0)  // đã đọc được DHT11 (nhiệt độ, độ ẩm)
#define STATUS_RTC_VALID    (1 << 1)  // đọc được giờ từ TinyRTC
#define STATUS_STALE        (1 << 3)  // DHT11 lỗi lần này, đang dùng lại giá trị cũ

// Byte dùng cho trường không có dữ liệu (lỗi hoặc không được chọn)
#define ADV_INVALID_BYTE    0xFF

typedef struct
{
  // Flags (3 byte)
  uint8_t len_flags;
  uint8_t type_flags;
  uint8_t val_flags;

  // Manufacturer Specific Data (length, type 0xFF, company ID, dữ liệu)
  uint8_t len_manuf;
  uint8_t type_manuf;
  uint8_t company_LO;
  uint8_t company_HI;

  // Dữ liệu của đồ án (12 byte). Mọi số đều ở dạng BCD để Simplicity Connect
  // hiện hex mà đọc được như số thập phân.
  uint8_t temp[2];   // nhiệt độ x10 (độ C), vd 27,3 C -> 02 73
  uint8_t hum[2];    // độ ẩm x10 (%RH), vd 60,5 % -> 06 05
  uint8_t hour;      // giờ
  uint8_t minute;    // phút
  uint8_t second;    // giây
  uint8_t day;       // ngày
  uint8_t month;     // tháng
  uint8_t year;      // năm (2 chữ số cuối)
  uint8_t status;    // cờ trạng thái (STATUS_*)
  uint8_t seq;       // số thứ tự gói, tăng mỗi lần cập nhật (kiểm tra gói mới)

  // Tên thiết bị (độ dài thay đổi nên để cuối gói)
  uint8_t len_name;
  uint8_t type_name;
  char name[NAME_MAX_LENGTH];

  // Hai biến dưới KHÔNG được phát đi, chỉ để quản lý
  char dummy;        // chỗ cho ký tự kết thúc chuỗi
  uint8_t data_size; // độ dài thực của gói quảng bá
} CustomAdv_t;

// Dữ liệu một lần đọc (DHT11 và TinyRTC). Số ở dạng nhị phân thường; custom_adv.c đổi sang BCD
// khi đưa vào gói. Trường không hợp lệ (valid = false) sẽ được đặt 0xFF trong gói.
typedef struct
{
  bool     temp_valid;
  int16_t  temp_x10;
  bool     hum_valid;
  uint16_t hum_x10;
  bool     time_valid;
  uint8_t  hour, minute, second;
  uint8_t  day, month, year;
  uint8_t  status;
} att_data_t;

// Ghi dữ liệu vào gói (chưa gửi cho stack), tăng seq. Tách riêng để kiểm thử trên PC.
void adv_set_values(CustomAdv_t *pData, const att_data_t *d);
void fill_adv_packet(CustomAdv_t *pData, uint8_t flags, uint16_t companyID,
                     const char *name);
void start_adv(CustomAdv_t *pData, uint8_t advertising_set_handle);
void update_adv_data(CustomAdv_t *pData, uint8_t advertising_set_handle,
                     const att_data_t *data);
#ifdef __cplusplus
}
#endif

#endif
