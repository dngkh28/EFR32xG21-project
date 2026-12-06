/*
 * gpio.h
 *
 *  Created on: Dec 2, 2026
 *      Author: dung
 */
#ifndef DRIVERS_GPIO_C_
#define DRIVERS_GPIO_C_

#include <stdint.h>
#include <stddef.h>
#include "em_device.h"

/* Định nghĩa các Port trên EFR32MG21 (Port A, B, C, D) */
typedef enum {
    GPIO_PORT_A = 0,
    GPIO_PORT_B = 1,
    GPIO_PORT_C = 2,
    GPIO_PORT_D = 3
} GPIO_Port_t;

/* Các chế độ hoạt động của chân GPIO (4-bit MODE trong thanh ghi MODEL / MODEH) */
typedef enum {
    GPIO_MODE_DISABLED           = 0x0U, // Ngắt kết nối (High-Z)
    GPIO_MODE_INPUT              = 0x1U, // Input thả nổi (Floating)
    GPIO_MODE_INPUT_PULL         = 0x2U, // Input có kéo trở (DOUT quyết định Pull-up/Pull-down)
    GPIO_MODE_INPUT_PULL_FILTER  = 0x3U, // Input có kéo trở + bộ lọc nhiễu glitch
    GPIO_MODE_PUSH_PULL          = 0x4U, // Output Push-Pull chuẩn
    GPIO_MODE_PUSH_PULL_ALT      = 0x5U, // Output Push-Pull dùng cấu hình Alternate (slew rate/drive)
    GPIO_MODE_WIRED_OR           = 0x6U, // Open-Source
    GPIO_MODE_WIRED_OR_PULLDOWN  = 0x7U, // Open-Source có Pull-down
    GPIO_MODE_WIRED_AND          = 0x8U, // Open-Drain (dùng cho I2C)
    GPIO_MODE_WIRED_AND_FILTER   = 0x9U, // Open-Drain + lọc nhiễu
    GPIO_MODE_WIRED_AND_PULLUP   = 0xAU, // Open-Drain có Pull-up nội
    GPIO_MODE_WIRED_AND_PULLUP_F = 0xBU  // Open-Drain có Pull-up nội + lọc nhiễu
} GPIO_Mode_t;


/* Cấu hình Pull-up / Pull-down hoặc mức logic khởi tạo */
typedef enum {
    GPIO_PIN_LOW  = 0,
    GPIO_PIN_HIGH = 1
} GPIO_PinState_t;

/* Struct cấu hình cho một chân GPIO */
typedef struct {
    GPIO_Port_t     Port;
    uint8_t         Pin;        // 0 -> 15
    GPIO_Mode_t     Mode;
    GPIO_PinState_t PullOrOut;  // Với InputPull: 0=PullDown, 1=PullUp. Với Output: mức khởi tạo
} GPIO_Handle_t;


/* Nguyên mẫu các hàm API */
void GPIO_EnableClock(void);
void GPIO_DisableClock(void);
void GPIO_Init(const GPIO_Handle_t *pGPIOx);
void GPIO_WritePin(GPIO_Port_t port, uint8_t pin, GPIO_PinState_t state);
uint8_t GPIO_ReadPin(GPIO_Port_t port, uint8_t pin);
void GPIO_TogglePin(GPIO_Port_t port, uint8_t pin);

#endif /* DRIVERS_GPIO_C_ */

