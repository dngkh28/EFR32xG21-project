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
#include "em_common.h"
#include "app_assert.h"
#include "sl_bluetooth.h"
#include "sl_sleeptimer.h"
#include "sl_clock_manager.h"
#include "sl_iostream.h"
#include "sl_iostream_handles.h"
#include "sl_simple_led_instances.h"
#include "app.h"
#include "att_hw.h"
#include "att_proto.h"
#include "att_lcd.h"
#include "rtc_ds1307.h"
#include "rc522.h"
#include "custom_adv.h"

// ---------------------------------------------------------------------------
// Đồ án câu 1: đọc thẻ RFID (RC522, SPI) và TinyRTC (I2C), hiển thị LCD, gửi PC qua UART,
// quảng bá BLE. PC cấu hình qua UART bằng giao thức khung (att_proto).
// ---------------------------------------------------------------------------

#define TICK_MS          100                  // nhịp timer cơ sở
#define RX_IDLE_RESET_MS 300                  // bỏ khung nhận dở nếu im lặng quá lâu
#define SIGNAL_TICK      (1 << 0)

CustomAdv_t sData;                            // gói quảng bá đang phát

static sl_sleeptimer_timer_handle_t tick_timer;
static uint8_t  advertising_set_handle = 0xff;
static bool     adv_ready = false;

static att_cfg_t    cfg;                      // cấu hình hiện tại (PC có thể đổi)
static att_parser_t parser;
static uint32_t     rx_idle_ms = 0;
static uint16_t     sample_seq = 0;

// Trạng thái đầu đọc và thẻ
#define ABSENT_TICKS     3                    // số lần dò liên tiếp không thấy thẻ thì coi là đã rút thẻ
#define RFID_RETRY_TICKS 20                   // thử khởi tạo lại chip RC522 mỗi 2 s khi mất kết nối
static bool        rfid_ok = false;
static bool        card_present = false;      // đang có thẻ trên đầu đọc (đã tính một sự kiện)
static uint8_t     absent_ticks = 0;
static uint8_t     retry_ticks = 0;
static bool        have_event = false;        // đã có ít nhất một lần quẹt
static uint32_t    ms_since_event = 0;
static uint16_t    scans = 0;
static att_report_t last;                     // báo cáo của lần quẹt gần nhất
static bool        rtc_valid = false;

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

// ---------------------------------------------------------------------------
// Hiển thị và quảng bá
// ---------------------------------------------------------------------------
static void refresh_outputs(void)
{
  uint8_t st = last.status & ATT_ST_RTC_OK;
  if (rfid_ok) {
    st |= ATT_ST_RFID_OK;
  }

  // Gói quảng bá: chỉ đưa vào các thông tin được chọn (info_mask)
  adv_values_t av = {0};
  av.uid_valid = have_event && (cfg.info_mask & ATT_INFO_UID);
  av.uid_len = last.uid_len;
  memcpy(av.uid, last.uid, sizeof(av.uid));
  av.time_valid = have_event && (last.status & ATT_ST_RTC_OK) && (cfg.info_mask & ATT_INFO_TIME);
  av.hour = last.hour;
  av.minute = last.minute;
  av.second = last.second;
  av.day = last.day;
  av.month = last.month;
  av.year = last.year;
  av.status = (uint8_t)(last.status | st);
  if (adv_ready) {
    update_adv_data(&sData, advertising_set_handle, &av);
  }

  // LCD
  att_view_t v;
  memset(&v, 0, sizeof(v));
  v.uid_valid = have_event;
  v.uid_len = last.uid_len;
  memcpy(v.uid, last.uid, sizeof(v.uid));
  v.scans = scans;
  v.rtc_valid = have_event && (last.status & ATT_ST_RTC_OK);
  v.year = last.year;
  v.month = last.month;
  v.day = last.day;
  v.hour = last.hour;
  v.minute = last.minute;
  v.second = last.second;
  v.status = st;
  v.cfg = cfg;
  att_lcd_update(&v);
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
// Đọc thẻ: dò đầu đọc, ghi nhận sự kiện quẹt (UID + giờ TinyRTC)
// ---------------------------------------------------------------------------

// Điền giờ TinyRTC vào báo cáo r; trả cờ ATT_ST_RTC_OK nếu đọc được
static uint8_t fill_time(att_report_t *r)
{
  rtc_time_t t;
  if (rtc_read(&t) == RTC_OK) {
    r->year = t.year;
    r->month = t.month;
    r->day = t.day;
    r->hour = t.hour;
    r->minute = t.minute;
    r->second = t.second;
    rtc_valid = true;
    return ATT_ST_RTC_OK;
  }
  r->year = r->month = r->day = 0;
  r->hour = r->minute = r->second = 0;
  rtc_valid = false;
  return 0;
}

static void fill_uid(att_report_t *r, const rc522_uid_t *u)
{
  memset(r->uid, 0, sizeof(r->uid));
  memcpy(r->uid, u->bytes, u->len);
  r->uid_len = u->len;
}

// Ghi nhận một lần quẹt thẻ mới
static void record_event(const rc522_uid_t *u)
{
  memset(&last, 0, sizeof(last));
  uint8_t st = ATT_ST_RFID_OK | ATT_ST_CARD;
  st |= fill_time(&last);
  fill_uid(&last, u);
  last.status = st;
  last.seq = sample_seq++;
  have_event = true;
  scans++;
  ms_since_event = 0;

  sl_led_toggle(&sl_led_led0);   // LED nháy mỗi lần quẹt thẻ
  refresh_outputs();
  if (cfg.stream) {
    send_report(0);
  }
}

// Gọi mỗi nhịp 100 ms
static void poll_rfid(void)
{
  if (ms_since_event < 0xFFFFFF00u) {
    ms_since_event += TICK_MS;
  }

  if (!rfid_ok) {
    // Mất chip: thử khởi tạo lại định kỳ
    if (++retry_ticks >= RFID_RETRY_TICKS) {
      retry_ticks = 0;
      if (rc522_init()) {
        rfid_ok = true;
        refresh_outputs();
      }
    }
    return;
  }

  rc522_uid_t u;
  rc522_result_t r = rc522_read_uid(&u);

  if (r == RC522_ERR_CHIP) {
    rfid_ok = false;
    card_present = false;
    refresh_outputs();
    return;
  }

  if (r == RC522_OK) {
    absent_ticks = 0;
    bool same = have_event && last.uid_len == u.len && memcmp(last.uid, u.bytes, u.len) == 0;
    // Sự kiện mới: thẻ khác, hoặc cùng thẻ vừa được đặt lại sau khoảng chống lặp
    bool is_event = !same || (!card_present && ms_since_event >= (uint32_t)cfg.period_s * 1000U);
    card_present = true;
    if (is_event) {
      record_event(&u);
    }
  } else if (absent_ticks < ABSENT_TICKS) {
    if (++absent_ticks >= ABSENT_TICKS) {
      card_present = false;       // đã rút thẻ
    }
  }
}

// ---------------------------------------------------------------------------
// Xử lý lệnh từ PC
// ---------------------------------------------------------------------------
static void apply_config(const att_cfg_t *n)
{
  bool adv_changed = (n->adv_ms != cfg.adv_ms);
  cfg = *n;
  if (adv_changed) {
    adv_apply_interval();
  }
  refresh_outputs();             // LCD hiện cấu hình mới ngay
}

static void handle_frame(const att_frame_t *f)
{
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
      rtc_time_t t = { f->payload[0], f->payload[1], f->payload[2],
                       f->payload[3], f->payload[4], f->payload[5] };
      if (!rtc_time_valid(&t)) {
        send_nak(f->cmd, f->seq, ATT_ERR_BAD_PARAM);
        break;
      }
      if (rtc_set(&t) == RTC_OK) {
        send_ack(f->cmd, f->seq, 0);
      } else {
        send_nak(f->cmd, f->seq, ATT_ERR_RTC);
      }
      break;
    }

    case ATT_CMD_READ_NOW: {
      // Dò đầu đọc ngay một lần; không tính là một lần quẹt (không đổi bộ đếm, LCD, quảng bá)
      att_report_t rep;
      memset(&rep, 0, sizeof(rep));
      uint8_t st = rfid_ok ? ATT_ST_RFID_OK : 0;
      st |= fill_time(&rep);
      rc522_uid_t u;
      if (rfid_ok && rc522_read_uid(&u) == RC522_OK) {
        fill_uid(&rep, &u);
        st |= ATT_ST_CARD;
      }
      rep.status = st;
      rep.seq = sample_seq++;
      uint8_t p[ATT_REPORT_PAYLOAD_LEN];
      att_report_pack(&rep, p);
      uart_send(ATT_RSP_REPORT, f->seq, p, ATT_REPORT_PAYLOAD_LEN);
      break;
    }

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

  poll_rfid();
}

/**************************************************************************//**
 * Application Init
 *****************************************************************************/
SL_WEAK void app_init(void)
{
  sl_status_t sc;

  sl_clock_manager_enable_bus_clock(SL_BUS_CLOCK_GPIO);

  // Cấu hình mặc định
  cfg.period_s = ATT_DEFAULT_PERIOD_S;
  cfg.info_mask = ATT_INFO_ALL;
  cfg.adv_ms = ATT_DEFAULT_ADV_MS;
  cfg.stream = 1;
  att_parser_init(&parser);
  memset(&last, 0, sizeof(last));

  // Phần cứng: TinyRTC (I2C), RC522 (SPI), LCD
  (void)rtc_init();
  rfid_ok = rc522_init();
  (void)att_lcd_init();
  refresh_outputs();

  sc = sl_sleeptimer_start_periodic_timer_ms(&tick_timer, TICK_MS, tick_cb, NULL, 0, 0);
  app_assert_status(sc);
}

/**************************************************************************//**
 * Application Process Action: nhận lệnh UART ngay khi có byte đến
 *****************************************************************************/
SL_WEAK void app_process_action(void)
{
  uart_poll();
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
      refresh_outputs();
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
