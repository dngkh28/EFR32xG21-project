/***************************************************************************//**
 * @file custom_adv.c
 * @brief Gói quảng bá tuỳ chỉnh: MSSV (RFID) + giờ (TinyRTC)
 ******************************************************************************/

#include <string.h>
#include "custom_adv.h"

// Ghi dữ liệu mới vào các trường thay đổi của gói và tính lại độ dài.
static void set_fields(CustomAdv_t *pData, const att_data_t *d)
{
  // MSSV: byte cao trước, vd 0x23207069 -> 23 20 70 69
  pData->mssv[0] = (d->mssv_bcd >> 24) & 0xFF;
  pData->mssv[1] = (d->mssv_bcd >> 16) & 0xFF;
  pData->mssv[2] = (d->mssv_bcd >> 8) & 0xFF;
  pData->mssv[3] = d->mssv_bcd & 0xFF;

  pData->hour = d->hour;
  pData->minute = d->minute;
  pData->second = d->second;
  pData->day = d->day;
  pData->month = d->month;
  pData->year = d->year;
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
  set_fields(pData, &zero);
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
  set_fields(pData, data);

  // Nạp gói mới (áp dụng từ lần phát kế tiếp)
  sc = sl_bt_legacy_advertiser_set_data(advertising_set_handle, 0, pData->data_size, (const uint8_t *)pData);
  app_assert(sc == SL_STATUS_OK,
             "[E: 0x%04x] Failed to set advertising data\n",
             (int)sc);
}
