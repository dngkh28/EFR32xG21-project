/***************************************************************************//**
 * @file dht11.c
 * @brief Driver DHT11. Phần giải mã tách riêng khỏi phần phần cứng để kiểm thử trên PC.
 ******************************************************************************/
#include <string.h>
#include "dht11.h"

void dht11_bits_from_widths(const uint16_t high_us[40], uint8_t raw[5])
{
  memset(raw, 0, 5);
  for (int i = 0; i < 40; i++) {
    raw[i / 8] = (uint8_t)(raw[i / 8] << 1);
    if (high_us[i] > DHT11_BIT_THRESHOLD_US) {
      raw[i / 8] |= 1;
    }
  }
}

dht11_result_t dht11_decode(const uint8_t raw[5], int16_t *temp_x10, uint16_t *hum_x10)
{
  uint8_t sum = (uint8_t)(raw[0] + raw[1] + raw[2] + raw[3]);
  if (sum != raw[4]) {
    return DHT11_ERR_CHECKSUM;
  }
  // DHT11: raw[0]/raw[1] = độ ẩm nguyên/thập phân, raw[2]/raw[3] = nhiệt độ nguyên/thập phân
  uint16_t hum = (uint16_t)(raw[0] * 10 + (raw[1] % 10));
  int16_t temp = (int16_t)((raw[2] & 0x7F) * 10 + (raw[3] % 10));
  if (raw[2] & 0x80) {
    temp = (int16_t)(-temp);          // bit dấu (phòng khi dùng DHT22 tương thích)
  }
  if (raw[0] > 100 || temp < 0 || temp > 600) {
    return DHT11_ERR_RANGE;
  }
  *temp_x10 = temp;
  *hum_x10 = hum;
  return DHT11_OK;
}

#ifndef DHT11_HOST_TEST

#include "gpio.h"
#include "em_device.h"
#include "sl_udelay.h"

// Bộ đếm chu kỳ CPU (DWT) cho phép đo xung ở độ phân giải dưới 1 us
static uint32_t cycles_per_us = 1;

static inline uint32_t cyc(void)
{
  return DWT->CYCCNT;
}

static inline void data_low(void)
{
  GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_LOW);    // Open-Drain: kéo DATA xuống
}

static inline void data_release(void)
{
  GPIO_WritePin(DHT11_GPIO_PORT, DHT11_GPIO_PIN, GPIO_PIN_HIGH);   // thả DATA (pull-up kéo lên)
}

void dht11_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  GPIO_EnableClock();
  GPIO_Handle_t pin = {
    .Port = DHT11_GPIO_PORT,
    .Pin = DHT11_GPIO_PIN,
    .Mode = GPIO_MODE_WIRED_AND_PULLUP,    // đọc DIN và ghi DOUT trên cùng một chân
    .PullOrOut = GPIO_PIN_HIGH             // nghỉ ở mức cao (đã thả)
  };
  GPIO_Init(&pin);
}

// Chờ DATA đạt mức level. Trả về thời gian đã chờ (us), hoặc -1 nếu quá timeout_us.
static int32_t wait_level(uint8_t level, uint32_t timeout_us)
{
  uint32_t start = cyc();
  uint32_t limit = timeout_us * cycles_per_us;
  while ((uint32_t)(cyc() - start) < limit) {
    if (GPIO_ReadPin(DHT11_GPIO_PORT, DHT11_GPIO_PIN) == level) {
      return (int32_t)((cyc() - start) / cycles_per_us);
    }
  }
  return -1;
}

dht11_result_t dht11_read(int16_t *temp_x10, uint16_t *hum_x10)
{
  uint16_t high_us[40];
  uint8_t raw[5];

  cycles_per_us = SystemCoreClock / 1000000U;
  if (cycles_per_us == 0) {
    cycles_per_us = 1;
  }

  // 1) Tín hiệu start: kéo xuống >= 18 ms rồi thả
  data_low();
  sl_udelay_wait(20000);
  data_release();

  // 2) DHT11 trả lời: xuống ~80 us, lên ~80 us
  if (wait_level(0, 120) < 0) {
    return DHT11_ERR_NO_RESPONSE;
  }
  if (wait_level(1, 120) < 0) {
    return DHT11_ERR_TIMEOUT;
  }
  if (wait_level(0, 120) < 0) {
    return DHT11_ERR_TIMEOUT;
  }

  // 3) 40 bit: mỗi bit = mức thấp ~50 us rồi mức cao 27 us (0) hoặc 70 us (1)
  for (int i = 0; i < 40; i++) {
    if (wait_level(1, 100) < 0) {
      return DHT11_ERR_TIMEOUT;
    }
    int32_t w = wait_level(0, 120);
    if (w < 0) {
      return DHT11_ERR_TIMEOUT;
    }
    high_us[i] = (uint16_t)w;
  }

  dht11_bits_from_widths(high_us, raw);
  return dht11_decode(raw, temp_x10, hum_x10);
}

#endif // DHT11_HOST_TEST
