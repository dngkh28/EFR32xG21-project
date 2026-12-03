/***************************************************************************//**
 * @file
 * @brief Core application logic.
 *******************************************************************************
 * # License
 * <b>Copyright 2020 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * SPDX-License-Identifier: Zlib
 *
 * The licensor of this software is Silicon Laboratories Inc.
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 ******************************************************************************/
#include <stdbool.h>
#include "em_common.h"
#include "app_assert.h"
#include "sl_bluetooth.h"
#include "sl_sleeptimer.h"
#include "app.h"
#include "app_log.h"
#include "sl_simple_led_instances.h"
#include "custom_adv.h"
#include "app_lcd.h"
#include "ds1307.h"
#include <stdio.h>

// Chu kỳ quảng bá (ms). Đơn vị của stack là 0,625 ms nên số điền = ms x 1,6.
// Sau này nối với lệnh cấu hình từ PC (UART).
#define ADV_INTERVAL_MS   1000
#define ADV_INTERVAL_UNIT (ADV_INTERVAL_MS * 8 / 5)

// Chu kỳ đọc RFID và TinyRTC (ms)
#define READ_PERIOD_MS    1000

// Tín hiệu gửi cho event handler của stack (an toàn khi gọi từ ngắt)
#define SIGNAL_TICK       (1 << 0)

CustomAdv_t sData;                    // gói quảng bá đang phát

static uint8_t advertising_set_handle = 0xff; // handle do stack cấp
static bool adv_ready = false;                // true sau khi boot và bắt đầu phát
static sl_sleeptimer_timer_handle_t read_timer;

/***************************************************************************//**
 * Hai hàm đọc dữ liệu:
 *   - rfid_read(): vẫn GIẢ LẬP (MSSV cố định), chờ ghép module RFID thật.
 *   - rtc_read():  đọc giờ THẬT từ TinyRTC (DS1307, I2C).
 * Trả về true nếu đọc thành công.
 ******************************************************************************/
static bool rfid_read(uint32_t *mssv_bcd)
{
  *mssv_bcd = 0x00000001;   // MSSV giả lập
  return true;
}

static uint8_t to_bcd(uint8_t v)
{
  return (uint8_t)(((v / 10) << 4) | (v % 10));
}

// Đọc giờ thật từ TinyRTC (DS1307, I2C) rồi đổi sang BCD để đưa vào gói quảng bá.
// DS1307_GetTime() trả giá trị thập phân; trả 0 nếu thành công.
// Đọc lỗi (không có ACK, dao động dừng) thì đặt các trường giờ là 0xFF và trả false.
static bool rtc_read(att_data_t *d)
{
  DS1307_Time_t t;

  if (DS1307_GetTime(&t) != 0) {
    d->hour = d->minute = d->second = 0xFF;
    d->day = d->month = d->year = 0xFF;
    return false;
  }

  d->hour = to_bcd(t.hour);
  d->minute = to_bcd(t.minute);
  d->second = to_bcd(t.second);
  d->day = to_bcd(t.date);       // ngày trong tháng (t.day là thứ trong tuần)
  d->month = to_bcd(t.month);
  d->year = to_bcd(t.year);
  return true;
}

// Đọc cả hai nguồn và gom thành một bản ghi
static void read_sensors(att_data_t *d)
{
  d->status = 0;
  if (rfid_read(&d->mssv_bcd)) {
    d->status |= STATUS_RFID_VALID;
  }
  if (rtc_read(d)) {
    d->status |= STATUS_RTC_VALID;
  }
}

// Timer hết hạn (trong ngắt): chỉ gửi tín hiệu, việc nặng làm trong event handler
static void read_timer_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  sl_bt_external_signal(SIGNAL_TICK);
}

DS1307_Time_t rtc_time;

char time_string[20];
char date_string[20];

/**************************************************************************//**
 * Application Init: chạy timer lặp lại để đọc cảm biến theo chu kỳ.
 *****************************************************************************/
SL_WEAK void app_init(void)
{
  sl_status_t sc;
  app_log("AttendanceCard boot\r\n");

  // TinyRTC (DS1307, I2C) và LCD (từ nhánh feature/sensor)
  DS1307_Init(I2C0);


  // Cai dat thoi gian ban dau
  rtc_time.hour   = 12;
  rtc_time.minute = 44;
  rtc_time.second = 0;

  rtc_time.day   = 1;
  rtc_time.date  = 29;
  rtc_time.month = 11;
  rtc_time.year  = 26;

  DS1307_SetTime(&rtc_time);
  memlcd_app_init();

  // Timer lặp lại để đọc dữ liệu và cập nhật gói quảng bá (từ nhánh BLE_code)
  sc = sl_sleeptimer_start_periodic_timer_ms(&read_timer,
                                             READ_PERIOD_MS,
                                             read_timer_cb,
                                             NULL,
                                             0,
                                             0);
  app_assert_status(sc);
}

/**************************************************************************//**
 * Application Process Action.
 *****************************************************************************/
SL_WEAK void app_process_action(void)
{
  memlcd_app_process_action();   // vẽ lại LCD (từ nhánh feature/sensor)
}

/**************************************************************************//**
 * Bộ xử lý sự kiện của stack Bluetooth.
 *****************************************************************************/
void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;
  att_data_t d;

  switch (SL_BT_MSG_ID(evt->header)) {
    // -------------------------------
    // Boot xong: tạo advertising set, đặt chu kỳ, nạp gói và bắt đầu phát
    case sl_bt_evt_system_boot_id:
      sc = sl_bt_advertiser_create_set(&advertising_set_handle);
      app_assert_status(sc);

      // Chu kỳ quảng bá
      sc = sl_bt_advertiser_set_timing(
        advertising_set_handle,
        ADV_INTERVAL_UNIT, // chu kỳ nhỏ nhất
        ADV_INTERVAL_UNIT, // chu kỳ lớn nhất
        0,                 // thời gian phát: 0 = không giới hạn
        0);                // số sự kiện tối đa: 0 = không giới hạn
      app_assert_status(sc);

      // Phát trên cả 3 kênh quảng bá 37, 38, 39
      sc = sl_bt_advertiser_set_channel_map(advertising_set_handle, 7);
      app_assert_status(sc);

      // Tạo gói quảng bá, điền dữ liệu đọc đầu tiên rồi bắt đầu phát
      fill_adv_packet(&sData, FLAG, COMPANY_ID, ADV_NAME);
      read_sensors(&d);
      update_adv_data(&sData, advertising_set_handle, &d);
      start_adv(&sData, advertising_set_handle);
      adv_ready = true;
      sl_led_turn_on(&sl_led_led0);   // LED sáng: quảng bá đã bắt đầu
      app_log("Started advertising, name=%s, interval=%d ms\r\n", ADV_NAME, ADV_INTERVAL_MS);
      break;

    // -------------------------------
    case sl_bt_evt_connection_opened_id:
      break;

    // -------------------------------
    // Ngắt kết nối: phát lại với gói tuỳ chỉnh
    case sl_bt_evt_connection_closed_id:
      read_sensors(&d);
      update_adv_data(&sData, advertising_set_handle, &d);
      start_adv(&sData, advertising_set_handle);
      break;

    // -------------------------------
    // Timer đọc cảm biến hết hạn: đọc RFID và TinyRTC rồi cập nhật gói
    case sl_bt_evt_system_external_signal_id:
      if (adv_ready
          && (evt->data.evt_system_external_signal.extsignals & SIGNAL_TICK)) {
        read_sensors(&d);
        update_adv_data(&sData, advertising_set_handle, &d);
        sl_led_toggle(&sl_led_led0);  // LED nháy mỗi lần cập nhật gói
        app_log("seq=%u MSSV=%08lX time=%02X:%02X:%02X date=%02X/%02X/20%02X status=0x%02X\r\n",
                (unsigned int)sData.seq, (unsigned long)d.mssv_bcd,
                (unsigned int)d.hour, (unsigned int)d.minute, (unsigned int)d.second,
                (unsigned int)d.day, (unsigned int)d.month, (unsigned int)d.year,
                (unsigned int)d.status);
      }
      break;

    default:
      break;
  }
}
