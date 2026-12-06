/***************************************************************************//**
 * @file dht11.h
 * @brief Driver DHT11 (giao thức một dây), dùng driver GPIO của project (Mylib/gpio.h).
 *
 * Trình tự đọc: MCU kéo DATA xuống >= 18 ms rồi thả; DHT11 trả lời (xuống 80 us, lên 80 us),
 * rồi gửi 40 bit. Mỗi bit gồm mức thấp ~50 us và mức cao ~27 us (bit 0) hoặc ~70 us (bit 1).
 * 40 bit = độ ẩm (nguyên, thập phân), nhiệt độ (nguyên, thập phân), tổng kiểm tra.
 *
 * Chân DATA đặt ở chế độ Open-Drain có pull-up nội (GPIO_MODE_WIRED_AND_PULLUP): ghi 0 là kéo
 * xuống, ghi 1 là thả, đọc DIN để biết mức trên dây. Module DHT11 3 chân thường đã có điện trở
 * kéo lên ngoài (khoảng 10 kΩ); nếu dùng cảm biến trần thì cần thêm điện trở này.
 ******************************************************************************/
#ifndef DHT11_H
#define DHT11_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Chân DATA: PD03 (EXP 13). Đổi ở đây nếu nối vào chân khác (PD02 dùng chung LED0 của app).
#define DHT11_GPIO_PORT   GPIO_PORT_D
#define DHT11_GPIO_PIN    3

typedef enum {
  DHT11_OK = 0,
  DHT11_ERR_NO_RESPONSE,   // cảm biến không kéo DATA xuống sau tín hiệu start
  DHT11_ERR_TIMEOUT,       // một mức xung dài quá thời gian cho phép
  DHT11_ERR_CHECKSUM,      // tổng kiểm tra sai
  DHT11_ERR_RANGE          // giá trị ngoài dải hợp lý (nhiệt độ 0..60 C, độ ẩm 0..100 %RH)
} dht11_result_t;

#define DHT11_BIT_THRESHOLD_US  48   // độ rộng mức cao > ngưỡng thì là bit 1

// Giải mã 40 độ rộng xung mức cao (us) thành 5 byte. Kiểm tra được trên PC.
void dht11_bits_from_widths(const uint16_t high_us[40], uint8_t raw[5]);

// Kiểm tra tổng kiểm tra và đổi 5 byte thành nhiệt độ/độ ẩm (x10). Kiểm tra được trên PC.
dht11_result_t dht11_decode(const uint8_t raw[5], int16_t *temp_x10, uint16_t *hum_x10);

#ifndef DHT11_HOST_TEST
// Cấu hình chân DATA và bộ đếm chu kỳ (DWT) để đo thời gian.
void dht11_init(void);

// Đọc một lần (khoảng 25 ms, chặn). Cách nhau ít nhất 1 giây giữa hai lần gọi.
dht11_result_t dht11_read(int16_t *temp_x10, uint16_t *hum_x10);
#endif

#ifdef __cplusplus
}
#endif

#endif // DHT11_H
