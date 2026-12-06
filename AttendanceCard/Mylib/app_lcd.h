/*
 * lcd_app.h
 *
 *  Created on: Nov 4, 2024
 *      Author: Phat_Dang
 */

#ifndef APP_LCD_H_
#define APP_LCD_H_

#include <stdint.h>
#include <stdbool.h>

void memlcd_app_init(void);

// Đặt giá trị DHT11 để hiện lên LCD (nhiệt độ, độ ẩm x10). valid = false thì LCD hiện "ERR".
void memlcd_app_set_dht(bool valid, int16_t temp_x10, uint16_t hum_x10);

void memlcd_app_update(void);

void memlcd_app_process_action(void);


#endif /* APP_LCD_H_ */
