/*
 * gpio.c
 *
 *  Created on: Dec 2, 2026
 *      Author: dung
 */

#include "gpio.h"
#include <stddef.h> // Bổ sung để định nghĩa NULL


/**
 * @brief Bật xung nhịp cho ngoại vi GPIO qua CMU
 */
void GPIO_EnableClock(void) {
    /* Trên EFR32MG21, CMU không có thanh ghi CLKEN0; clock cho GPIO được cấp tự động khi truy cập */
    (void)CMU;
}

void GPIO_DisableClock(void) {
    /* Clock cho GPIO tự động ngắt khi không có truy cập bus hoặc khi vào chế độ ngủ sâu (EM2/EM3) */
    (void)CMU;
}

/**
 * @brief Khởi tạo chế độ và trạng thái ban đầu cho chân GPIO
 * @param pGPIOx Con trỏ tới struct cấu hình chân GPIO
 */
void GPIO_Init(const GPIO_Handle_t *pGPIOx) {
    if (pGPIOx == NULL || pGPIOx->Pin > 15U) {
        return;
    }

    uint8_t port = (uint8_t)pGPIOx->Port;
    uint8_t pin  = pGPIOx->Pin;

    /* 1. Thiết lập mức DOUT trước khi đổi mode (để chọn Pull-up/down hoặc mức xuất ban đầu) */
    if (pGPIOx->PullOrOut == GPIO_PIN_HIGH) {
        GPIO->P_SET[port].DOUT = (1UL << pin);
    } else {
        GPIO->P_CLR[port].DOUT = (1UL << pin);
    }

    /* 2. Cấu hình 4-bit Mode vào thanh ghi MODEL (pin 0..7) hoặc MODEH (pin 8..15) */
    if (pin < 8U) {
        uint32_t shift = pin * 4U;
        GPIO->P[port].MODEL = (GPIO->P[port].MODEL & ~(0xFUL << shift)) | ((uint32_t)pGPIOx->Mode << shift);
    } else {
        uint32_t shift = (pin - 8U) * 4U;
        GPIO->P[port].MODEH = (GPIO->P[port].MODEH & ~(0xFUL << shift)) | ((uint32_t)pGPIOx->Mode << shift);
    }
}

/**
 * @brief Xuất mức logic 0 hoặc 1 ra chân GPIO
 */
void GPIO_WritePin(GPIO_Port_t port, uint8_t pin, GPIO_PinState_t state) {
    if (pin > 15U) return;

    if (state == GPIO_PIN_HIGH) {
        GPIO->P_SET[port].DOUT = (1UL << pin);
    } else {
        GPIO->P_CLR[port].DOUT = (1UL << pin);
    }
}

/**
 * @brief Đọc trạng thái mức logic hiện tại của chân GPIO
 * @return 1 nếu mức cao, 0 nếu mức thấp
 */
uint8_t GPIO_ReadPin(GPIO_Port_t port, uint8_t pin) {
    if (pin > 15U) return 0U;

    return (uint8_t)((GPIO->P[port].DIN >> pin) & 0x1UL);
}

/**
 * @brief Đảo trạng thái hiện tại của chân Output GPIO
 */
void GPIO_TogglePin(GPIO_Port_t port, uint8_t pin) {
    if (pin > 15U) return;

    GPIO->P_TGL[port].DOUT = (1UL << pin);
}

