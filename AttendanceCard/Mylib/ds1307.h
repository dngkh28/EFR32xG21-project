/*
 * ds1307.h
 *
 *  Created on: Nov 29, 2026
 *      Author: LENOVO
 */

#ifndef MYLIB_DS1307_H_
#define MYLIB_DS1307_H_


#ifndef DS1307_H
#define DS1307_H

#include <stdint.h>
#include "em_i2c.h"

#define DS1307_ADDRESS  0x68

typedef struct
{
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t date;
    uint8_t month;
    uint8_t year;

} DS1307_Time_t;

// Khoi tao thu vien
void DS1307_Init(I2C_TypeDef *i2c);

// Ghi thanh ghi
int DS1307_WriteReg(uint8_t reg, uint8_t value);

// Doc thanh ghi
int DS1307_ReadReg(uint8_t reg, uint8_t *value);

// Cai dat thoi gian
int DS1307_SetTime(DS1307_Time_t *time);

// Doc thoi gian
int DS1307_GetTime(DS1307_Time_t *time);

// Chuyen doi BCD
uint8_t DecimalToBCD(uint8_t value);
uint8_t BCDToDecimal(uint8_t value);

#endif


#endif /* MYLIB_DS1307_H_ */
