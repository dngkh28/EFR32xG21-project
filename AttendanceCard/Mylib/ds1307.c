/*
 * ds1307.c
 *
 *  Created on: Nov 29, 2026
 *      Author: LENOVO
 */


#include "ds1307.h"

static I2C_TypeDef *ds1307_i2c;

//================ KHOI TAO ================

void DS1307_Init(I2C_TypeDef *i2c)
{
    ds1307_i2c = i2c;
}

//================ CHUYEN DOI BCD ==========

uint8_t DecimalToBCD(uint8_t value)
{
    return ((value / 10) << 4) | (value % 10);
}

uint8_t BCDToDecimal(uint8_t value)
{
    return ((value >> 4) * 10) + (value & 0x0F);
}

//================ I2C TRANSFER ============

static int DS1307_Transfer(I2C_TransferSeq_TypeDef *seq)
{
    I2C_TransferReturn_TypeDef result;
    uint32_t timeout = 100000;

    if (ds1307_i2c == 0)
        return -1;

    result = I2C_TransferInit(ds1307_i2c, seq);

    while (result == i2cTransferInProgress)
    {
        if (timeout-- == 0)
        {
            ds1307_i2c->CMD = I2C_CMD_ABORT;
            return -1;
        }

        result = I2C_Transfer(ds1307_i2c);
    }

    return (result == i2cTransferDone) ? 0 : -1;
}

//================ GHI THANH GHI ===========

int DS1307_WriteReg(uint8_t reg, uint8_t value)
{
    I2C_TransferSeq_TypeDef seq = {0};

    uint8_t buffer[2] = {reg, value};

    seq.addr = DS1307_ADDRESS << 1;
    seq.flags = I2C_FLAG_WRITE;

    seq.buf[0].data = buffer;
    seq.buf[0].len = 2;

    return DS1307_Transfer(&seq);
}

//================ DOC THANH GHI ===========

int DS1307_ReadReg(uint8_t reg, uint8_t *value)
{
    I2C_TransferSeq_TypeDef seq = {0};

    seq.addr = DS1307_ADDRESS << 1;
    seq.flags = I2C_FLAG_WRITE_READ;

    seq.buf[0].data = &reg;
    seq.buf[0].len = 1;

    seq.buf[1].data = value;
    seq.buf[1].len = 1;

    return DS1307_Transfer(&seq);
}

//================ CAI DAT THOI GIAN =======

int DS1307_SetTime(DS1307_Time_t *time)
{
    I2C_TransferSeq_TypeDef seq = {0};
    uint8_t buffer[8];

    if (time->second > 59 ||
        time->minute > 59 ||
        time->hour > 23 ||
        time->day < 1 || time->day > 7 ||
        time->date < 1 || time->date > 31 ||
        time->month < 1 || time->month > 12 ||
        time->year > 99)
    {
        return -1;
    }

    buffer[0] = 0x00;

    buffer[1] = DecimalToBCD(time->second) & 0x7F;
    buffer[2] = DecimalToBCD(time->minute);
    buffer[3] = DecimalToBCD(time->hour) & 0x3F;
    buffer[4] = DecimalToBCD(time->day);
    buffer[5] = DecimalToBCD(time->date);
    buffer[6] = DecimalToBCD(time->month);
    buffer[7] = DecimalToBCD(time->year);

    seq.addr = DS1307_ADDRESS << 1;
    seq.flags = I2C_FLAG_WRITE;

    seq.buf[0].data = buffer;
    seq.buf[0].len = 8;

    return DS1307_Transfer(&seq);
}

//================ DOC THOI GIAN ===========

int DS1307_GetTime(DS1307_Time_t *time)
{
    I2C_TransferSeq_TypeDef seq = {0};

    uint8_t reg = 0x00;
    uint8_t buffer[7];

    seq.addr = DS1307_ADDRESS << 1;
    seq.flags = I2C_FLAG_WRITE_READ;

    seq.buf[0].data = &reg;
    seq.buf[0].len = 1;

    seq.buf[1].data = buffer;
    seq.buf[1].len = 7;

    if (DS1307_Transfer(&seq) != 0)
    {
        return -1;
    }

    // Kiem tra Clock Halt
    if (buffer[0] & 0x80)
        return -2;

    time->second = BCDToDecimal(buffer[0] & 0x7F);
    time->minute = BCDToDecimal(buffer[1] & 0x7F);

    // Ho tro ca che do 12h va 24h
    if (buffer[2] & 0x40)
    {
        time->hour = BCDToDecimal(buffer[2] & 0x1F) % 12;

        if (buffer[2] & 0x20)
            time->hour += 12;
    }
    else
    {
        time->hour = BCDToDecimal(buffer[2] & 0x3F);
    }

    time->day   = BCDToDecimal(buffer[3] & 0x07);
    time->date  = BCDToDecimal(buffer[4] & 0x3F);
    time->month = BCDToDecimal(buffer[5] & 0x1F);
    time->year  = BCDToDecimal(buffer[6]);

    return 0;
}
