/*
 * lcd.c
 *
 *  Created on: Nov 4, 2024
 *      Author: Phat_Dang
 */
#include <stdio.h>
#include <stdbool.h>
#include "sl_board_control.h"
#include "em_assert.h"
#include "glib.h"
#include "dmd.h"
#include "sl_sleeptimer.h"
#include "ds1307.h"
#include "app_lcd.h"

#ifndef LCD_MAX_LINES
#define LCD_MAX_LINES      11
#endif

/*******************************************************************************
 ***************************  LOCAL VARIABLES   ********************************
 ******************************************************************************/
static GLIB_Context_t glibContext;
static int currentLine = 0;


static volatile bool clockTick = false;

// Giá trị DHT11 do app.c cập nhật, LCD chỉ hiển thị
static bool     dhtValid = false;
static int16_t  dhtTemp_x10 = 0;
static uint16_t dhtHum_x10 = 0;
static char     dht_string[24];

/*******************************************************************************
 **************************   LOCAL FUNCTIONS   ********************************
 ******************************************************************************/
static sl_sleeptimer_timer_handle_t clockTimer;

extern DS1307_Time_t rtc_time;

extern char time_string[20];
extern char date_string[20];

/***************************************************************************//**
 * Timer callback, called every second. Only updates the time and sets a flag,
 * the display is redrawn in memlcd_app_process_action().
 ******************************************************************************/


/*******************************************************************************
 **************************   GLOBAL FUNCTIONS   *******************************
 ******************************************************************************/

/***************************************************************************//**
 * Initialize example.
 ******************************************************************************/

static void clock_timer_callback(
    sl_sleeptimer_timer_handle_t *handle,
    void *data)
{
    (void)handle;
    (void)data;

    clockTick = true;
}

void memlcd_app_init(void)
{
    uint32_t status;

    /* Enable the memory lcd */
    status = sl_board_enable_display();
    EFM_ASSERT(status == SL_STATUS_OK);

    /* Initialize DMD */
    status = DMD_init(0);
    EFM_ASSERT(status == DMD_OK);

    /* Initialize GLIB */
    status = GLIB_contextInit(&glibContext);
    EFM_ASSERT(status == GLIB_OK);

    glibContext.backgroundColor = White;
    glibContext.foregroundColor = Black;

    GLIB_clear(&glibContext);

    GLIB_setFont(&glibContext,
                 (GLIB_Font_t *)&GLIB_FontNarrow6x8);

    DMD_updateDisplay();

    // Start periodic timer: 1000 ms
    status = sl_sleeptimer_start_periodic_timer_ms(
                 &clockTimer,
                 1000,
                 clock_timer_callback,
                 NULL,
                 0,
                 0);
    EFM_ASSERT(status == SL_STATUS_OK);

    // Update lan dau
    clockTick = true;
}


void memlcd_app_set_dht(bool valid, int16_t temp_x10, uint16_t hum_x10)
{
    dhtValid = valid;
    dhtTemp_x10 = temp_x10;
    dhtHum_x10 = hum_x10;
}

void memlcd_app_update(void)
{
    int result;

    result = DS1307_GetTime(&rtc_time);

    GLIB_clear(&glibContext);

    currentLine = 0;

    GLIB_drawStringOnLine(&glibContext,
                          "Nguyen Ngoc Dung",
                          currentLine++,
                          GLIB_ALIGN_LEFT,
                          5, 5, true);

    GLIB_drawStringOnLine(&glibContext,
                          "RTC DS1307",
                          currentLine++,
                          GLIB_ALIGN_LEFT,
                          5, 5, true);

    if (result == 0)
    {
        // Chuyen thoi gian thanh chuoi
        snprintf(time_string,
                 sizeof(time_string),
                 "%02d:%02d:%02d",
                 rtc_time.hour,
                 rtc_time.minute,
                 rtc_time.second);

        // Chuyen ngay thang nam thanh chuoi
        snprintf(date_string,
                 sizeof(date_string),
                 "%02d/%02d/20%02d",
                 rtc_time.date,
                 rtc_time.month,
                 rtc_time.year);

        // Hien thi gio phut giay
        GLIB_drawStringOnLine(&glibContext,
                              time_string,
                              currentLine++,
                              GLIB_ALIGN_LEFT,
                              5, 5, true);

        // Hien thi ngay thang nam
        GLIB_drawStringOnLine(&glibContext,
                              date_string,
                              currentLine++,
                              GLIB_ALIGN_LEFT,
                              5, 5, true);
    }
    else
    {
        // Hien thi loi neu khong doc duoc RTC
        GLIB_drawStringOnLine(&glibContext,
                              "RTC ERROR",
                              currentLine++,
                              GLIB_ALIGN_LEFT,
                              5, 5, true);
    }

    // Nhiet do va do am (DHT11)
    if (dhtValid)
    {
        snprintf(dht_string, sizeof(dht_string), "T: %d.%d C",
                 dhtTemp_x10 / 10, dhtTemp_x10 % 10);
        GLIB_drawStringOnLine(&glibContext, dht_string, currentLine++,
                              GLIB_ALIGN_LEFT, 5, 5, true);

        snprintf(dht_string, sizeof(dht_string), "H: %u.%u %%",
                 dhtHum_x10 / 10, dhtHum_x10 % 10);
        GLIB_drawStringOnLine(&glibContext, dht_string, currentLine++,
                              GLIB_ALIGN_LEFT, 5, 5, true);
    }
    else
    {
        GLIB_drawStringOnLine(&glibContext, "DHT11 ERROR", currentLine++,
                              GLIB_ALIGN_LEFT, 5, 5, true);
    }

    DMD_updateDisplay();
}




/***************************************************************************//**
 * Ticking function.
 ******************************************************************************/
void memlcd_app_process_action(void)
{
  if (clockTick) {
    clockTick = false;
    memlcd_app_update();
  }
}

