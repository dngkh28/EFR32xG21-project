/***************************************************************************//**
 * @file rc522.c
 * @brief Driver RC522. Phần tính toán tách khỏi phần cứng để kiểm thử trên PC.
 ******************************************************************************/
#include <string.h>
#include "rc522.h"

uint16_t rc522_crc_a(const uint8_t *data, size_t len)
{
  uint16_t crc = 0x6363;
  for (size_t i = 0; i < len; i++) {
    uint8_t ch = (uint8_t)(data[i] ^ (crc & 0xFF));
    ch = (uint8_t)(ch ^ (ch << 4));
    crc = (uint16_t)((crc >> 8) ^ ((uint16_t)ch << 8) ^ ((uint16_t)ch << 3) ^ (ch >> 4));
  }
  return crc;
}

bool rc522_bcc_ok(const uint8_t b[5])
{
  return (uint8_t)(b[0] ^ b[1] ^ b[2] ^ b[3]) == b[4];
}

bool rc522_assemble_uid(const uint8_t cl1[5], const uint8_t cl2[5], rc522_uid_t *u)
{
  if (!rc522_bcc_ok(cl1)) {
    return false;
  }
  if (cl1[0] == 0x88) {                      // cascade tag: UID 7 byte
    if (cl2 == NULL || !rc522_bcc_ok(cl2)) {
      return false;
    }
    u->len = 7;
    memcpy(&u->bytes[0], &cl1[1], 3);
    memcpy(&u->bytes[3], &cl2[0], 4);
  } else {
    u->len = 4;
    memcpy(u->bytes, cl1, 4);
    memset(&u->bytes[4], 0, RC522_UID_MAX - 4);
  }
  return true;
}

#ifndef RC522_HOST_TEST

#include "att_hw.h"
#include "em_gpio.h"
#include "sl_udelay.h"

// ---- thanh ghi MFRC522 ----
#define REG_COMMAND      0x01
#define REG_COM_IRQ      0x04
#define REG_ERROR        0x06
#define REG_FIFO_DATA    0x09
#define REG_FIFO_LEVEL   0x0A
#define REG_CONTROL      0x0C
#define REG_BIT_FRAMING  0x0D
#define REG_MODE         0x11
#define REG_TX_CONTROL   0x14
#define REG_TX_ASK       0x15
#define REG_T_MODE       0x2A
#define REG_T_PRESCALER  0x2B
#define REG_T_RELOAD_H   0x2C
#define REG_T_RELOAD_L   0x2D
#define REG_VERSION      0x37

#define CMD_IDLE         0x00
#define CMD_TRANSCEIVE   0x0C
#define CMD_SOFT_RESET   0x0F

#define IRQ_TIMER        0x01
#define IRQ_ERR          0x02
#define IRQ_IDLE         0x10
#define IRQ_RX           0x20
#define ERR_MASK         0x1B      // BufferOvfl | CollErr | Parity | Proto

#define PICC_WUPA        0x52
#define PICC_HLTA        0x50
#define PICC_SEL_CL1     0x93
#define PICC_SEL_CL2     0x95

#define SPI_HALF_US      1         // nửa chu kỳ SCK, khoảng vài trăm kHz, dư cho MFRC522 (tối đa 10 MHz)

static void spi_delay(void)
{
  sl_udelay_wait(SPI_HALF_US);
}

static uint8_t spi_xfer(uint8_t out)
{
  uint8_t in = 0;
  for (int i = 7; i >= 0; i--) {
    if (out & (1u << i)) {
      GPIO_PinOutSet(ATT_RC522_MOSI_PORT, ATT_RC522_MOSI_PIN);
    } else {
      GPIO_PinOutClear(ATT_RC522_MOSI_PORT, ATT_RC522_MOSI_PIN);
    }
    spi_delay();
    GPIO_PinOutSet(ATT_RC522_SCK_PORT, ATT_RC522_SCK_PIN);
    spi_delay();
    in = (uint8_t)((in << 1) | (GPIO_PinInGet(ATT_RC522_MISO_PORT, ATT_RC522_MISO_PIN) ? 1 : 0));
    GPIO_PinOutClear(ATT_RC522_SCK_PORT, ATT_RC522_SCK_PIN);
  }
  return in;
}

static void reg_write(uint8_t reg, uint8_t val)
{
  GPIO_PinOutClear(ATT_RC522_CS_PORT, ATT_RC522_CS_PIN);
  spi_xfer((uint8_t)((reg << 1) & 0x7E));
  spi_xfer(val);
  GPIO_PinOutSet(ATT_RC522_CS_PORT, ATT_RC522_CS_PIN);
}

static uint8_t reg_read(uint8_t reg)
{
  GPIO_PinOutClear(ATT_RC522_CS_PORT, ATT_RC522_CS_PIN);
  spi_xfer((uint8_t)(((reg << 1) & 0x7E) | 0x80));
  uint8_t v = spi_xfer(0x00);
  GPIO_PinOutSet(ATT_RC522_CS_PORT, ATT_RC522_CS_PIN);
  return v;
}

static void reg_set_bits(uint8_t reg, uint8_t mask)
{
  reg_write(reg, (uint8_t)(reg_read(reg) | mask));
}

static void reg_clear_bits(uint8_t reg, uint8_t mask)
{
  reg_write(reg, (uint8_t)(reg_read(reg) & (uint8_t)~mask));
}

bool rc522_present(void)
{
  uint8_t v = reg_read(REG_VERSION);
  return v == 0x91 || v == 0x92 || v == 0x88;
}

bool rc522_init(void)
{
  GPIO_PinModeSet(ATT_RC522_CS_PORT, ATT_RC522_CS_PIN, gpioModePushPull, 1);
  GPIO_PinModeSet(ATT_RC522_SCK_PORT, ATT_RC522_SCK_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(ATT_RC522_MOSI_PORT, ATT_RC522_MOSI_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(ATT_RC522_MISO_PORT, ATT_RC522_MISO_PIN, gpioModeInput, 0);

  reg_write(REG_COMMAND, CMD_SOFT_RESET);
  for (int i = 0; i < 50; i++) {              // chờ chip dậy (bit PowerDown của CommandReg về 0), tối đa ~50 ms
    sl_udelay_wait(1000);
    if ((reg_read(REG_COMMAND) & 0x10) == 0) {
      break;
    }
  }

  // Bộ định thời: 13,56 MHz / (2*0xA9+1) = 40 kHz, nạp 100 -> timeout 2,5 ms
  reg_write(REG_T_MODE, 0x80);                // TAuto: tự chạy khi kết thúc phát
  reg_write(REG_T_PRESCALER, 0xA9);
  reg_write(REG_T_RELOAD_H, 0x00);
  reg_write(REG_T_RELOAD_L, 0x64);
  reg_write(REG_TX_ASK, 0x40);                // điều chế ASK 100 %
  reg_write(REG_MODE, 0x3D);                  // CRC khởi tạo 0x6363 (ISO 14443-A)
  reg_set_bits(REG_TX_CONTROL, 0x03);         // bật anten (TX1, TX2)
  return rc522_present();
}

// Gửi tx_len byte (tx_bits_last: số bit của byte cuối, 0 = 8 bit), nhận vào rx. Trả số byte nhận
// (kèm số bit lẻ của byte cuối qua *rx_last_bits), hoặc -1 nếu lỗi/timeout.
static int transceive(const uint8_t *tx, uint8_t tx_len, uint8_t tx_last_bits,
                      uint8_t *rx, uint8_t rx_cap, uint8_t *rx_last_bits)
{
  reg_write(REG_COMMAND, CMD_IDLE);
  reg_write(REG_COM_IRQ, 0x7F);               // xoá cờ ngắt
  reg_write(REG_FIFO_LEVEL, 0x80);            // xả FIFO
  for (uint8_t i = 0; i < tx_len; i++) {
    reg_write(REG_FIFO_DATA, tx[i]);
  }
  reg_write(REG_BIT_FRAMING, (uint8_t)(tx_last_bits & 0x07));
  reg_write(REG_COMMAND, CMD_TRANSCEIVE);
  reg_set_bits(REG_BIT_FRAMING, 0x80);        // StartSend

  uint8_t irq = 0;
  int guard = 3000;                           // tối đa ~30 ms, timer của chip cắt sớm hơn (2,5 ms)
  while (guard-- > 0) {
    irq = reg_read(REG_COM_IRQ);
    if (irq & (IRQ_RX | IRQ_IDLE | IRQ_TIMER | IRQ_ERR)) {
      break;
    }
    sl_udelay_wait(10);
  }
  reg_clear_bits(REG_BIT_FRAMING, 0x80);
  if (guard <= 0 || (irq & IRQ_TIMER) || !(irq & IRQ_RX)) {
    return -1;
  }
  if (reg_read(REG_ERROR) & ERR_MASK) {
    return -1;
  }
  uint8_t n = reg_read(REG_FIFO_LEVEL);
  if (n == 0 || n > rx_cap) {
    return -1;
  }
  for (uint8_t i = 0; i < n; i++) {
    rx[i] = reg_read(REG_FIFO_DATA);
  }
  *rx_last_bits = (uint8_t)(reg_read(REG_CONTROL) & 0x07);
  return n;
}

// Chống va chạm một cấp cascade: gửi SEL 0x20, nhận 5 byte (4 UID + BCC)
static rc522_result_t anticoll(uint8_t sel, uint8_t out[5])
{
  uint8_t tx[2] = { sel, 0x20 };
  uint8_t lb;
  int n = transceive(tx, 2, 0, out, 5, &lb);
  if (n != 5 || !rc522_bcc_ok(out)) {
    return RC522_ERR_PROTO;
  }
  return RC522_OK;
}

// Chọn thẻ theo 5 byte vừa nhận; trả SAK qua *sak
static rc522_result_t select_card(uint8_t sel, const uint8_t id5[5], uint8_t *sak)
{
  uint8_t tx[9];
  tx[0] = sel;
  tx[1] = 0x70;
  memcpy(&tx[2], id5, 5);
  uint16_t crc = rc522_crc_a(tx, 7);
  tx[7] = (uint8_t)(crc & 0xFF);
  tx[8] = (uint8_t)(crc >> 8);
  uint8_t rx[3];
  uint8_t lb;
  int n = transceive(tx, 9, 0, rx, 3, &lb);
  if (n != 3) {
    return RC522_ERR_PROTO;
  }
  uint16_t rc = rc522_crc_a(rx, 1);
  if (rx[1] != (uint8_t)(rc & 0xFF) || rx[2] != (uint8_t)(rc >> 8)) {
    return RC522_ERR_PROTO;
  }
  *sak = rx[0];
  return RC522_OK;
}

rc522_result_t rc522_read_uid(rc522_uid_t *u)
{
  uint8_t atqa[2];
  uint8_t lb;
  uint8_t wupa = PICC_WUPA;

  if (!rc522_present()) {
    return RC522_ERR_CHIP;
  }
  // 1) WUPA (khung ngắn 7 bit), đánh thức cả thẻ đang HALT
  if (transceive(&wupa, 1, 7, atqa, 2, &lb) != 2) {
    return RC522_ERR_NO_CARD;
  }

  // 2) Cấp cascade 1
  uint8_t cl1[5], cl2[5], sak;
  rc522_result_t r = anticoll(PICC_SEL_CL1, cl1);
  if (r != RC522_OK) {
    return r;
  }
  r = select_card(PICC_SEL_CL1, cl1, &sak);
  if (r != RC522_OK) {
    return r;
  }

  // 3) Cấp cascade 2 nếu UID 7 byte (SAK bit 2 = UID chưa đủ)
  const uint8_t *p2 = NULL;
  if (sak & 0x04) {
    if (cl1[0] != 0x88) {
      return RC522_ERR_PROTO;
    }
    r = anticoll(PICC_SEL_CL2, cl2);
    if (r != RC522_OK) {
      return r;
    }
    if (cl2[0] == 0x88) {
      return RC522_ERR_PROTO;                 // UID 10 byte: không hỗ trợ
    }
    r = select_card(PICC_SEL_CL2, cl2, &sak);
    if (r != RC522_OK) {
      return r;
    }
    p2 = cl2;
  }
  if (!rc522_assemble_uid(cl1, p2, u)) {
    return RC522_ERR_PROTO;
  }

  // 4) HLTA: cho thẻ nghỉ, lần dò sau dùng WUPA để đánh thức lại (thẻ không phản hồi HLTA)
  uint8_t hlt[4] = { PICC_HLTA, 0x00, 0, 0 };
  uint16_t crc = rc522_crc_a(hlt, 2);
  hlt[2] = (uint8_t)(crc & 0xFF);
  hlt[3] = (uint8_t)(crc >> 8);
  uint8_t dummy[2];
  (void)transceive(hlt, 4, 0, dummy, sizeof(dummy), &lb);
  return RC522_OK;
}

#endif // RC522_HOST_TEST
