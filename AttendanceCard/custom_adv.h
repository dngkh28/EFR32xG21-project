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
#define ADV_NAME     "ATT-01" // tên thiết bị

// Tổng gói = 3 (Flags) + 20 (Manufacturer) + 2 + tên <= 31 -> tên tối đa 6 ký tự
#define NAME_MAX_LENGTH 6

#define ADV_INVALID_BYTE 0xFF  // byte dùng cho trường không có dữ liệu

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

  // Dữ liệu (16 byte). UID dạng byte thô (hiện hex trong Simplicity Connect); giờ và ngày dạng BCD.
  uint8_t uid_len;   // độ dài UID (4 hoặc 7), 0xFF nếu không có/không được chọn
  uint8_t uid[7];    // UID thẻ quẹt gần nhất, UID 4 byte thì 3 byte sau là 0
  uint8_t hour;      // giờ   (BCD)
  uint8_t minute;    // phút
  uint8_t second;    // giây
  uint8_t day;       // ngày
  uint8_t month;     // tháng
  uint8_t year;      // năm (2 chữ số cuối)
  uint8_t status;    // cờ trạng thái (ATT_ST_*)
  uint8_t seq;       // số thứ tự gói, tăng mỗi lần cập nhật

  // Tên thiết bị
  uint8_t len_name;
  uint8_t type_name;
  char name[NAME_MAX_LENGTH];

  // Hai biến dưới KHÔNG được phát đi, chỉ để quản lý
  char dummy;
  uint8_t data_size; // độ dài thực của gói quảng bá
} CustomAdv_t;

// Giá trị đưa vào gói. Trường không hợp lệ hoặc không được chọn sẽ là 0xFF.
typedef struct
{
  bool     uid_valid;
  uint8_t  uid_len;
  uint8_t  uid[7];
  bool     time_valid;
  uint8_t  hour, minute, second;     // nhị phân
  uint8_t  day, month, year;         // nhị phân
  uint8_t  status;
} adv_values_t;

void fill_adv_packet(CustomAdv_t *pData, uint8_t flags, uint16_t companyID, const char *name);

// Ghi giá trị vào gói (chưa gửi cho stack). Tách riêng để kiểm thử trên PC.
void adv_set_values(CustomAdv_t *pData, const adv_values_t *v);

void start_adv(CustomAdv_t *pData, uint8_t advertising_set_handle);
void update_adv_data(CustomAdv_t *pData, uint8_t advertising_set_handle, const adv_values_t *v);

#ifdef __cplusplus
}
#endif

#endif
