/***************************************************************************//**
 * @file i2c_bb.h
 * @brief I2C master bit-bang (open-drain) cho TinyRTC.
 ******************************************************************************/
#ifndef I2C_BB_H
#define I2C_BB_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void i2c_bb_init(void);

// Nếu SDA bị slave giữ ở mức thấp, tạo 9 xung SCL rồi STOP để giải phóng bus.
void i2c_bb_bus_recover(void);

// Ghi len byte bắt đầu từ thanh ghi reg. Trả về true nếu mọi byte đều được ACK.
bool i2c_bb_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t len);

// Đọc len byte bắt đầu từ thanh ghi reg (repeated start). Trả về true nếu thành công.
bool i2c_bb_read_reg(uint8_t addr7, uint8_t reg, uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif // I2C_BB_H
