/***************************************************************************//**
 * @file att_hw.h
 * @brief Chân nối và tham số phần cứng của đồ án.
 *
 * Sơ đồ nối (header EXP của BRD4001A):
 *   TinyRTC SCL -> PD02 (EXP 11)     (trùng LED0, LED nháy theo bus, không hại)
 *   TinyRTC SDA -> PD03 (EXP 13)     (trùng LED1)
 *   RC522 SCK   -> PB01 (EXP 9)      (trùng BTN1, không bấm khi đọc)
 *   RC522 MOSI  -> PB00 (EXP 7)      (trùng BTN0, không bấm khi đọc)
 *   RC522 MISO  -> PC01 (EXP 6)      (trùng VCOM_RTS: đã tắt điều khiển luồng VCOM trong config)
 *   RC522 SDA(CS) -> PA04 (pad P22)  (KHÔNG có trên header EXP: là pad xuyên lỗ ở mép dưới của BRD4001A,
 *                                     trùng VCOM_CTS, đã tắt điều khiển luồng VCOM)
 *   RC522 RST   -> 3V3               (reset mềm bằng thanh ghi, không cần chân)
 *   Nguồn -> 3V3 (EXP 20), mass chung -> GND (EXP 1)
 *
 * Nguồn: UG427 mục 3.3 và 3.4. EXP 3, 5, 15, 16 là NC (không nối). Không dùng PC00..PC03 (SPI của EXP):
 * LCD của mainboard dùng chung PC00, PC02, PC03. PC04, PC05 dành cho Packet Trace (PTI).
 * TinyRTC (DS1307) đã có điện trở kéo lên trên module. RC522 chỉ chạy 3V3.
 ******************************************************************************/
#ifndef ATT_HW_H
#define ATT_HW_H

#include "em_gpio.h"

// ---- I2C (TinyRTC) ----
#define ATT_I2C_SCL_PORT   gpioPortD
#define ATT_I2C_SCL_PIN    2
#define ATT_I2C_SDA_PORT   gpioPortD
#define ATT_I2C_SDA_PIN    3
#define ATT_I2C_HALF_US    5          // nửa chu kỳ SCL (us), khoảng 80-100 kHz
#define ATT_DS1307_ADDR    0x68       // địa chỉ 7 bit

// ---- RC522 (SPI bit-bang) ----
#define ATT_RC522_SCK_PORT   gpioPortB
#define ATT_RC522_SCK_PIN    1
#define ATT_RC522_MOSI_PORT  gpioPortB
#define ATT_RC522_MOSI_PIN   0
#define ATT_RC522_MISO_PORT  gpioPortC
#define ATT_RC522_MISO_PIN   1
#define ATT_RC522_CS_PORT    gpioPortA
#define ATT_RC522_CS_PIN     4

// ---- thông tin thiết bị ----
#define ATT_DEFAULT_PERIOD_S   2
#define ATT_DEFAULT_ADV_MS     1000

#endif // ATT_HW_H
