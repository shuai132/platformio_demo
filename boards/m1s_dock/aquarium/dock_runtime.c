#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <FreeRTOS.h>
#include <task.h>
#include <bl808_glb.h>
#include <lcd.h>
#include <m1s_c906_xram_pwm.h>

void aquarium_start(void);

bool dock_display_init(void)
{
    if (st7789v_spi_init() != 0) {
        return false;
    }
    // The Dock's backlight is driven by the E907 firmware through XRAM.
    m1s_xram_pwm_init(0, 11, 2000, 25);
    m1s_xram_pwm_start(0, 11);
    return true;
}

void dock_display_write(uint16_t *pixels, int width, int height)
{
    st7789v_spi_draw_picture_blocking(0, 0, width - 1, height - 1, pixels);
}

uint32_t dock_micros(void)
{
    return (uint32_t)CPU_Get_MTimer_US();
}

void dock_yield(void)
{
    vTaskDelay(1);
}

void main(void)
{
    aquarium_start();
    for (;;) {
        dock_yield();
    }
}
