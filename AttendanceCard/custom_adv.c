/***************************************************************************//**
 * @file custom_adv.c
 * @brief Gói quảng bá tuỳ chỉnh: nhiệt độ và độ ẩm (DHT11) + giờ (TinyRTC)
 ******************************************************************************/

#include <string.h>
#include "custom_adv.h"

// Đổi số nguyên 0..99 sang BCD 1 byte (12 -> 0x12)
static uint8_t bcd8(uint8_t v)
{
  return (uint8_t)(((v / 10) << 4) | (v % 10));
}

// Đổi số 0..9999 sang BCD 2 byte (273 -> 02 73), ghi vào out[0..1]
static void bcd16(uint16_t v, uint8_t out[2])
{
  if (v > 9999) {
    out[0] = out[1] = ADV_INVALID_BYTE;
    return;
  }
  out[0] = bcd8((uint8_t)(v / 100));
  out[1] = bcd8((uint8_t)(v % 100));
}

// Ghi dữ liệu mới vào các trường thay đổi của gói và tính lại độ dài.
void adv_set_values(CustomAdv_t *pData, const att_data_t *d)
{
  if (d->temp_valid && d->temp_x10 >= 0) {
    bcd16((uint16_t)d->temp_x10, pData->temp);
  } else {
    pData->temp[0] = pData->temp[1] = ADV_INVALID_BYTE;
  }

  if (d->hum_valid) {
    bcd16(d->hum_x10, pData->hum);
  } else {
    pData->hum[0] = pData->hum[1] = ADV_INVALID_BYTE;
  }

  if (d->time_valid) {
    pData->hour = bcd8(d->hour);
    pData->minute = bcd8(d->minute);
    pData->second = bcd8(d->second);
    pData->day = bcd8(d->day);
    pData->month = bcd8(d->month);
    pData->year = bcd8(d->year);
  } else {
    pData->hour = pData->minute = pData->second = ADV_INVALID_BYTE;
    pData->day = pData->month = pData->year = ADV_INVALID_BYTE;
  }

  pData->status = d->status;
  pData->seq++;   // gói mới -> tăng số thứ tự (quay vòng 0..255)

  // Tổng độ dài gói quảng bá: Flags + Manufacturer + Name
  pData->data_size = 3 + (1 + pData->len_manuf) + (1 + pData->len_name);
}

void fill_adv_packet(CustomAdv_t *pData, uint8_t flags, uint16_t companyID,
                     const char *name)
{
  int n;

  memset(pData, 0, sizeof(*pData));

  pData->len_flags = 0x02;
  pData->type_flags = 0x01;
  pData->val_flags = flags;

  pData->len_manuf = 15;  // 1 (type) + 2 (company ID) + 12 (dữ liệu)
  pData->type_manuf = 0xFF;
  pData->company_LO = companyID & 0xFF;
  pData->company_HI = (companyID >> 8) & 0xFF;

  // Tên thiết bị: Complete Local Name (0x09)
  n = strlen(name);
  if (n > NAME_MAX_LENGTH) {
    n = NAME_MAX_LENGTH;
  }
  memcpy(pData->name, name, n);
  pData->type_name = 0x09;
  pData->len_name = 1 + n; // 1 byte type + số ký tự của tên

  pData->seq = 0xFF;       // gói đầu tiên sẽ có seq = 0
  att_data_t zero = {0};
  adv_set_values(pData, &zero);
}

void start_adv(CustomAdv_t *pData, uint8_t advertising_set_handle)
{
  sl_status_t sc;
  // Nạp gói quảng bá tuỳ chỉnh
  sc = sl_bt_legacy_advertiser_set_data(advertising_set_handle, 0, pData->data_size, (const uint8_t *)pData);
  app_assert(sc == SL_STATUS_OK,
             "[E: 0x%04x] Failed to set advertising data\n",
             (int)sc);

  // Bắt đầu phát (connectable) bằng gói vừa nạp
  sc = sl_bt_legacy_advertiser_start(advertising_set_handle, sl_bt_legacy_advertiser_connectable);
  app_assert(sc == SL_STATUS_OK,
             "[E: 0x%04x] Failed to start advertising\n",
             (int)sc);
}

void update_adv_data(CustomAdv_t *pData, uint8_t advertising_set_handle,
                     const att_data_t *data)
{
  sl_status_t sc;
  adv_set_values(pData, data);

  // Nạp gói mới (áp dụng từ lần phát kế tiếp)
  sc = sl_bt_legacy_advertiser_set_data(advertising_set_handle, 0, pData->data_size, (const uint8_t *)pData);
  app_assert(sc == SL_STATUS_OK,
             "[E: 0x%04x] Failed to set advertising data\n",
             (int)sc);
}
