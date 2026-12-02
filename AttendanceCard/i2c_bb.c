/***************************************************************************//**
 * @file i2c_bb.c
 * @brief I2C master bit-bang: chân dạng open-drain (gpioModeWiredAnd), bên ngoài có điện trở kéo lên.
 *        Ghi 1 = thả chân (được kéo lên), ghi 0 = kéo xuống. Đọc chân khi đã thả để lấy ACK/dữ liệu.
 ******************************************************************************/
#include "i2c_bb.h"
#include "att_hw.h"
#include "em_gpio.h"
#include "sl_udelay.h"

#define SCL_LOW()   GPIO_PinOutClear(ATT_I2C_SCL_PORT, ATT_I2C_SCL_PIN)
#define SCL_HIGH()  GPIO_PinOutSet(ATT_I2C_SCL_PORT, ATT_I2C_SCL_PIN)
#define SDA_LOW()   GPIO_PinOutClear(ATT_I2C_SDA_PORT, ATT_I2C_SDA_PIN)
#define SDA_HIGH()  GPIO_PinOutSet(ATT_I2C_SDA_PORT, ATT_I2C_SDA_PIN)
#define SDA_READ()  GPIO_PinInGet(ATT_I2C_SDA_PORT, ATT_I2C_SDA_PIN)
#define SCL_READ()  GPIO_PinInGet(ATT_I2C_SCL_PORT, ATT_I2C_SCL_PIN)
#define DELAY()     sl_udelay_wait(ATT_I2C_HALF_US)

#define STRETCH_TIMEOUT_US  1000   // chờ slave kéo giãn xung (clock stretching)

// Thả SCL và chờ SCL thực sự lên cao (slave có thể giữ). Trả về false nếu quá thời gian.
static bool scl_release(void)
{
  SCL_HIGH();
  for (uint32_t t = 0; t < STRETCH_TIMEOUT_US; t++) {
    if (SCL_READ()) {
      return true;
    }
    sl_udelay_wait(1);
  }
  return false;
}

void i2c_bb_init(void)
{
  GPIO_PinModeSet(ATT_I2C_SCL_PORT, ATT_I2C_SCL_PIN, gpioModeWiredAnd, 1);
  GPIO_PinModeSet(ATT_I2C_SDA_PORT, ATT_I2C_SDA_PIN, gpioModeWiredAnd, 1);
  DELAY();
}

void i2c_bb_bus_recover(void)
{
  SDA_HIGH();
  for (int i = 0; i < 9 && !SDA_READ(); i++) {
    SCL_LOW();
    DELAY();
    SCL_HIGH();
    DELAY();
  }
  // STOP
  SDA_LOW();
  DELAY();
  SCL_HIGH();
  DELAY();
  SDA_HIGH();
  DELAY();
}

static bool i2c_start(void)
{
  SDA_HIGH();
  if (!scl_release()) {
    return false;
  }
  DELAY();
  SDA_LOW();        // START: SDA xuống khi SCL cao
  DELAY();
  SCL_LOW();
  DELAY();
  return true;
}

static void i2c_stop(void)
{
  SDA_LOW();
  DELAY();
  (void)scl_release();
  DELAY();
  SDA_HIGH();       // STOP: SDA lên khi SCL cao
  DELAY();
}

// Gửi 1 byte, trả về true nếu slave ACK
static bool i2c_write_byte(uint8_t b)
{
  for (int i = 7; i >= 0; i--) {
    if (b & (1 << i)) {
      SDA_HIGH();
    } else {
      SDA_LOW();
    }
    DELAY();
    if (!scl_release()) {
      return false;
    }
    DELAY();
    SCL_LOW();
    DELAY();
  }
  // Xung ACK: thả SDA, đọc khi SCL cao
  SDA_HIGH();
  DELAY();
  if (!scl_release()) {
    return false;
  }
  DELAY();
  bool ack = (SDA_READ() == 0);
  SCL_LOW();
  DELAY();
  return ack;
}

// Đọc 1 byte, gửi ACK (ack=true) hoặc NACK (byte cuối)
static uint8_t i2c_read_byte(bool ack)
{
  uint8_t b = 0;
  SDA_HIGH();       // thả SDA để slave điều khiển
  for (int i = 0; i < 8; i++) {
    DELAY();
    (void)scl_release();
    DELAY();
    b = (uint8_t)((b << 1) | (SDA_READ() ? 1 : 0));
    SCL_LOW();
  }
  if (ack) {
    SDA_LOW();
  } else {
    SDA_HIGH();
  }
  DELAY();
  (void)scl_release();
  DELAY();
  SCL_LOW();
  DELAY();
  SDA_HIGH();
  return b;
}

bool i2c_bb_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t len)
{
  bool ok = i2c_start();
  ok = ok && i2c_write_byte((uint8_t)(addr7 << 1));   // ghi
  ok = ok && i2c_write_byte(reg);
  for (uint8_t i = 0; ok && i < len; i++) {
    ok = i2c_write_byte(data[i]);
  }
  i2c_stop();
  return ok;
}

bool i2c_bb_read_reg(uint8_t addr7, uint8_t reg, uint8_t *data, uint8_t len)
{
  if (len == 0) {
    return false;
  }
  bool ok = i2c_start();
  ok = ok && i2c_write_byte((uint8_t)(addr7 << 1));          // ghi con trỏ thanh ghi
  ok = ok && i2c_write_byte(reg);
  if (ok) {
    // Repeated START rồi đọc
    SDA_HIGH();
    DELAY();
    ok = scl_release();
    DELAY();
    SDA_LOW();
    DELAY();
    SCL_LOW();
    DELAY();
    ok = ok && i2c_write_byte((uint8_t)((addr7 << 1) | 1));  // đọc
  }
  for (uint8_t i = 0; ok && i < len; i++) {
    data[i] = i2c_read_byte(i + 1 < len);                      // byte cuối gửi NACK
  }
  i2c_stop();
  return ok;
}
