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
#include <string.h>
#include <stdio.h>
#include "em_common.h"
#include "app_assert.h"
#include "sl_bluetooth.h"
#include "sl_sleeptimer.h"
#include "sl_iostream.h"
#include "sl_iostream_handles.h"
#include "sl_simple_led_instances.h"
#include "app.h"
#include "custom_adv.h"
#include "app_lcd.h"
#include "ds1307.h"
#include "dht11.h"
#include "att_proto.h"
#include "att_filter.h"

// ---------------------------------------------------------------------------
// Đọc DHT11 (một dây, qua Mylib/gpio) và TinyRTC (I2C), hiển thị LCD, quảng bá BLE,
// gửi PC qua UART (VCOM). PC cấu hình qua UART bằng giao thức khung (att_proto).
// Mỗi lần lấy mẫu (khi bật tự gửi) firmware in một dòng chữ dễ đọc ra VCOM để xem bằng console của Studio.
// Khung nhị phân dành cho ứng dụng PC chỉ được gửi sau khi board đã nhận ít nhất một khung hợp lệ từ PC
// (ví dụ GET_CONFIG lúc ứng dụng kết nối), nên console chỉ có chữ khi chưa có ứng dụng PC nào nói chuyện.
// Ứng dụng PC bỏ qua chữ vì chỉ đồng bộ ở byte 0xAA, mà chữ ASCII không bao giờ là 0xAA.
// ---------------------------------------------------------------------------

#define TICK_MS          100                  // nhịp timer cơ sở
#define RX_IDLE_RESET_MS 300                  // bỏ khung nhận dở nếu im lặng quá lâu
#define SIGNAL_TICK      (1 << 0)

CustomAdv_t sData;                            // gói quảng bá đang phát

// Các biến toàn cục mà Mylib/app_lcd.c dùng
DS1307_Time_t rtc_time;
char time_string[20];
char date_string[20];

static sl_sleeptimer_timer_handle_t tick_timer;
static uint8_t  advertising_set_handle = 0xff; // handle do stack cấp
static bool     adv_ready = false;             // true sau khi boot và bắt đầu phát

static att_cfg_t    cfg;                      // cấu hình hiện tại (PC có thể đổi)
static att_filter_t filt_temp, filt_hum;
static att_parser_t parser;
static uint32_t     ms_since_sample = 0;
static uint32_t     rx_idle_ms = 0;
static uint16_t     sample_seq = 0;
static bool         host_seen = false;        // đã nhận ít nhất một khung hợp lệ từ PC kể từ khi reset

// Kết quả đo gần nhất (đã lọc)
static bool     have_dht = false;
static int16_t  cur_temp_x10 = 0;
static uint16_t cur_hum_x10 = 0;
static att_report_t last;                     // báo cáo gần nhất

// ---------------------------------------------------------------------------
// UART
// ---------------------------------------------------------------------------
static void uart_send(uint8_t cmd, uint8_t seq, const uint8_t *payload, uint8_t len)
{
  uint8_t buf[ATT_MAX_FRAME];
  size_t n = att_encode(buf, sizeof(buf), cmd, seq, payload, len);
  if (n > 0) {
    sl_iostream_write(sl_iostream_vcom_handle, buf, n);
  }
}

static void send_ack(uint8_t cmd, uint8_t seq, uint8_t status)
{
  uint8_t p[2] = { cmd, status };
  uart_send(ATT_RSP_ACK, seq, p, 2);
}

static void send_nak(uint8_t cmd, uint8_t seq, uint8_t err)
{
  uint8_t p[2] = { cmd, err };
  uart_send(ATT_RSP_NAK, seq, p, 2);
}

static void send_config(uint8_t seq)
{
  uint8_t p[ATT_CFG_PAYLOAD_LEN];
  att_cfg_pack(&cfg, p);
  uart_send(ATT_RSP_CONFIG, seq, p, ATT_CFG_PAYLOAD_LEN);
}

static void send_report(uint8_t seq)
{
  uint8_t p[ATT_REPORT_PAYLOAD_LEN];
  att_report_pack(&last, p);
  uart_send(ATT_RSP_REPORT, seq, p, ATT_REPORT_PAYLOAD_LEN);
}

// Dòng chữ dễ đọc, ví dụ "T=27.3C H=60.5% 09:30:15 05/12/2026 st=07 seq=7"; "--" nếu không có giá trị
static void print_text_line(void)
{
  char line[96];
  char t[12], h[12], clk[12], date[16];
  bool dht = (last.status & (ATT_ST_DHT_OK | ATT_ST_STALE)) != 0;

  if (dht && last.temp_x10 >= 0) {
    snprintf(t, sizeof(t), "%d.%dC", last.temp_x10 / 10, last.temp_x10 % 10);
  } else {
    snprintf(t, sizeof(t), "--");
  }
  if (dht) {
    snprintf(h, sizeof(h), "%u.%u%%", (unsigned)(last.hum_x10 / 10), (unsigned)(last.hum_x10 % 10));
  } else {
    snprintf(h, sizeof(h), "--");
  }
  if (last.status & ATT_ST_RTC_OK) {
    snprintf(clk, sizeof(clk), "%02u:%02u:%02u", last.hour, last.minute, last.second);
    snprintf(date, sizeof(date), "%02u/%02u/20%02u", last.day, last.month, last.year);
  } else {
    snprintf(clk, sizeof(clk), "--:--:--");
    snprintf(date, sizeof(date), "--/--/----");
  }
  int n = snprintf(line, sizeof(line), "T=%s H=%s %s %s st=%02X seq=%u%s%s\r\n", t, h, clk, date,
                   (unsigned)last.status, (unsigned)last.seq,
                   (last.status & ATT_ST_DHT_OK) ? "" : " [DHT11 loi]",
                   (last.status & ATT_ST_RTC_OK) ? "" : " [RTC loi]");
  if (n > 0) {
    sl_iostream_write(sl_iostream_vcom_handle, line, (size_t)n);
  }
}

// ---------------------------------------------------------------------------
// Hiển thị và quảng bá
// ---------------------------------------------------------------------------
static void refresh_outputs(void)
{
  bool dht_known = (last.status & (ATT_ST_DHT_OK | ATT_ST_STALE)) != 0;

  // LCD: giờ do Mylib/app_lcd.c tự đọc từ DS1307, ở đây chỉ đưa nhiệt độ và độ ẩm
  memlcd_app_set_dht(dht_known, last.temp_x10, last.hum_x10);

  // Gói quảng bá: chỉ đưa vào các thông tin được chọn (info_mask)
  if (adv_ready) {
    att_data_t d = {0};
    d.temp_valid = dht_known && (cfg.info_mask & ATT_INFO_TEMP);
    d.temp_x10 = last.temp_x10;
    d.hum_valid = dht_known && (cfg.info_mask & ATT_INFO_HUM);
    d.hum_x10 = last.hum_x10;
    d.time_valid = (last.status & ATT_ST_RTC_OK) && (cfg.info_mask & ATT_INFO_TIME);
    d.hour = last.hour;
    d.minute = last.minute;
    d.second = last.second;
    d.day = last.day;
    d.month = last.month;
    d.year = last.year;
    d.status = last.status;
    update_adv_data(&sData, advertising_set_handle, &d);
  }
}

// Đổi chu kỳ quảng bá: dừng, đặt chu kỳ mới (đơn vị 0,625 ms), phát lại với gói hiện tại
static void adv_apply_interval(void)
{
  if (!adv_ready) {
    return;
  }
  uint32_t units = (uint32_t)cfg.adv_ms * 8 / 5;
  sl_status_t sc = sl_bt_advertiser_stop(advertising_set_handle);
  app_assert_status(sc);
  sc = sl_bt_advertiser_set_timing(advertising_set_handle, units, units, 0, 0);
  app_assert_status(sc);
  start_adv(&sData, advertising_set_handle);
}

// ---------------------------------------------------------------------------
// Lấy mẫu: đọc TinyRTC + DHT11, lọc, cập nhật báo cáo
// ---------------------------------------------------------------------------
static void take_sample(void)
{
  uint8_t st = 0;

  // --- TinyRTC (I2C) ---
  DS1307_Time_t t;
  if (DS1307_GetTime(&t) == 0) {
    st |= ATT_ST_RTC_OK;
    last.year = t.year;
    last.month = t.month;
    last.day = t.date;           // ngày trong tháng (t.day là thứ trong tuần)
    last.hour = t.hour;
    last.minute = t.minute;
    last.second = t.second;
  } else {
    last.year = last.month = last.day = 0;
    last.hour = last.minute = last.second = 0;
  }

  // --- DHT11 (một dây) ---
  int16_t temp = 0;
  uint16_t hum = 0;
  if (dht11_read(&temp, &hum) == DHT11_OK) {
    st |= ATT_ST_DHT_OK;
    have_dht = true;
    cur_temp_x10 = (int16_t)att_filter_update(&filt_temp, temp);
    cur_hum_x10 = (uint16_t)att_filter_update(&filt_hum, hum);
    if (cfg.filter != ATT_FILTER_NONE) {
      st |= ATT_ST_FILTERED;
    }
  } else if (have_dht) {
    st |= ATT_ST_STALE;          // dùng lại giá trị tốt gần nhất
  }

  last.temp_x10 = cur_temp_x10;
  last.hum_x10 = cur_hum_x10;
  last.status = st;
  last.seq = sample_seq++;

  sl_led_toggle(&sl_led_led0);   // LED nháy mỗi lần lấy mẫu
  refresh_outputs();
}

// ---------------------------------------------------------------------------
// Xử lý lệnh từ PC
// ---------------------------------------------------------------------------
static void apply_config(const att_cfg_t *n)
{
  bool filter_changed = (n->filter != cfg.filter);
  bool adv_changed = (n->adv_ms != cfg.adv_ms);
  cfg = *n;
  if (filter_changed) {
    att_filter_init(&filt_temp, cfg.filter);
    att_filter_init(&filt_hum, cfg.filter);
  }
  if (adv_changed) {
    adv_apply_interval();
  }
  refresh_outputs();
}

// Thứ trong tuần cho DS1307 (1..7, 1 = Chủ nhật), thuật toán Sakamoto, năm 20YY
static uint8_t weekday_of(uint8_t yy, uint8_t month, uint8_t day)
{
  static const uint8_t tt[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  int y = 2000 + yy;
  if (month < 3) {
    y -= 1;
  }
  return (uint8_t)(((y + y / 4 - y / 100 + y / 400 + tt[month - 1] + day) % 7) + 1);
}

static bool time_fields_valid(const uint8_t *p)
{
  return p[0] <= 99 && p[1] >= 1 && p[1] <= 12 && p[2] >= 1 && p[2] <= 31
         && p[3] <= 23 && p[4] <= 59 && p[5] <= 59;
}

static void handle_frame(const att_frame_t *f)
{
  host_seen = true;              // có ứng dụng PC đang nói chuyện: từ giờ gửi cả khung nhị phân
  switch (f->cmd) {
    case ATT_CMD_PING:
      send_ack(f->cmd, f->seq, 0);
      break;

    case ATT_CMD_GET_CONFIG:
      send_config(f->seq);
      break;

    case ATT_CMD_SET_CONFIG: {
      if (f->len != ATT_CFG_PAYLOAD_LEN) {
        send_nak(f->cmd, f->seq, ATT_ERR_BAD_LENGTH);
        break;
      }
      att_cfg_t n;
      att_cfg_unpack(f->payload, &n);
      if (!att_cfg_validate(&n)) {
        send_nak(f->cmd, f->seq, ATT_ERR_BAD_PARAM);
        break;
      }
      apply_config(&n);
      send_config(f->seq);        // phản hồi lại cấu hình đã áp dụng
      break;
    }

    case ATT_CMD_SET_TIME: {
      if (f->len != ATT_TIME_PAYLOAD_LEN) {
        send_nak(f->cmd, f->seq, ATT_ERR_BAD_LENGTH);
        break;
      }
      if (!time_fields_valid(f->payload)) {
        send_nak(f->cmd, f->seq, ATT_ERR_BAD_PARAM);
        break;
      }
      DS1307_Time_t t;
      t.year = f->payload[0];
      t.month = f->payload[1];
      t.date = f->payload[2];
      t.hour = f->payload[3];
      t.minute = f->payload[4];
      t.second = f->payload[5];
      t.day = weekday_of(t.year, t.month, t.date);
      if (DS1307_SetTime(&t) == 0) {
        send_ack(f->cmd, f->seq, 0);
      } else {
        send_nak(f->cmd, f->seq, ATT_ERR_RTC);
      }
      break;
    }

    case ATT_CMD_READ_NOW:
      take_sample();
      send_report(f->seq);
      break;

    default:
      send_nak(f->cmd, f->seq, ATT_ERR_UNKNOWN_CMD);
      break;
  }
}

// Đọc các byte đã nhận (không chặn) và đưa vào bộ phân tích khung
static void uart_poll(void)
{
  uint8_t buf[32];
  size_t n = 0;

  while (sl_iostream_read(sl_iostream_vcom_handle, buf, sizeof(buf), &n) == SL_STATUS_OK && n > 0) {
    rx_idle_ms = 0;
    for (size_t i = 0; i < n; i++) {
      if (att_parser_feed(&parser, buf[i]) == ATT_PARSE_FRAME) {
        handle_frame(&parser.frame);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Timer cơ sở 100 ms: chỉ gửi tín hiệu (an toàn trong ngắt)
// ---------------------------------------------------------------------------
static void tick_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  sl_bt_external_signal(SIGNAL_TICK);
}

static void on_tick(void)
{
  uart_poll();

  // Khung nhận dở quá lâu thì bỏ để đồng bộ lại
  if (att_parser_busy(&parser)) {
    rx_idle_ms += TICK_MS;
    if (rx_idle_ms >= RX_IDLE_RESET_MS) {
      att_parser_reset(&parser);
      rx_idle_ms = 0;
    }
  }

  ms_since_sample += TICK_MS;
  if (ms_since_sample >= (uint32_t)cfg.period_s * 1000U) {
    ms_since_sample = 0;
    take_sample();
    if (cfg.stream) {
      if (host_seen) {
        send_report(0);
      }
      print_text_line();
    }
  }
}

/**************************************************************************//**
 * Application Init
 *****************************************************************************/
SL_WEAK void app_init(void)
{
  sl_status_t sc;

  // Cấu hình mặc định
  cfg.period_s = 2;                // DHT11 cần cách nhau ít nhất 1 giây
  cfg.filter = ATT_FILTER_MA3;
  cfg.info_mask = ATT_INFO_ALL;
  cfg.adv_ms = 1000;
  cfg.stream = 1;
  att_filter_init(&filt_temp, cfg.filter);
  att_filter_init(&filt_hum, cfg.filter);
  att_parser_init(&parser);
  memset(&last, 0, sizeof(last));

  // TinyRTC (DS1307, I2C): chỉ đặt giờ mặc định khi chip chưa chạy (chưa từng đặt giờ)
  DS1307_Init(I2C0);
  DS1307_Time_t t;
  if (DS1307_GetTime(&t) != 0) {
    rtc_time.hour = 12;
    rtc_time.minute = 44;
    rtc_time.second = 0;
    rtc_time.day = 1;
    rtc_time.date = 29;
    rtc_time.month = 11;
    rtc_time.year = 26;
    DS1307_SetTime(&rtc_time);
  }

  dht11_init();         // DHT11 một dây trên chân GPIO (Mylib/gpio)
  memlcd_app_init();    // LCD
  refresh_outputs();

  sc = sl_sleeptimer_start_periodic_timer_ms(&tick_timer, TICK_MS, tick_cb, NULL, 0, 0);
  app_assert_status(sc);
}

/**************************************************************************//**
 * Application Process Action: nhận lệnh UART ngay khi có byte đến, vẽ lại LCD
 *****************************************************************************/
SL_WEAK void app_process_action(void)
{
  uart_poll();
  memlcd_app_process_action();
}

/**************************************************************************//**
 * Bộ xử lý sự kiện của stack Bluetooth.
 *****************************************************************************/
void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;

  switch (SL_BT_MSG_ID(evt->header)) {
    // Boot xong: tạo advertising set, đặt chu kỳ, nạp gói và bắt đầu phát
    case sl_bt_evt_system_boot_id:
      sc = sl_bt_advertiser_create_set(&advertising_set_handle);
      app_assert_status(sc);

      uint32_t units = (uint32_t)cfg.adv_ms * 8 / 5;   // đơn vị 0,625 ms
      sc = sl_bt_advertiser_set_timing(advertising_set_handle, units, units, 0, 0);
      app_assert_status(sc);

      // Phát trên cả 3 kênh quảng bá 37, 38, 39
      sc = sl_bt_advertiser_set_channel_map(advertising_set_handle, 7);
      app_assert_status(sc);

      fill_adv_packet(&sData, FLAG, COMPANY_ID, ADV_NAME);
      start_adv(&sData, advertising_set_handle);
      adv_ready = true;
      sl_led_turn_on(&sl_led_led0);   // LED sáng: quảng bá đã bắt đầu
      take_sample();                  // có dữ liệu ngay, không đợi hết chu kỳ
      break;

    case sl_bt_evt_connection_opened_id:
      break;

    // Ngắt kết nối: phát lại với gói tuỳ chỉnh
    case sl_bt_evt_connection_closed_id:
      refresh_outputs();
      start_adv(&sData, advertising_set_handle);
      break;

    // Timer 100 ms
    case sl_bt_evt_system_external_signal_id:
      if (evt->data.evt_system_external_signal.extsignals & SIGNAL_TICK) {
        on_tick();
      }
      break;

    default:
      break;
  }
}
