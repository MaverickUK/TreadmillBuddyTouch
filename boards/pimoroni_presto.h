/*
 * Board definition for the Pimoroni Presto (RP2350B, 16MB flash, 8MB PSRAM,
 * 480x480 ST7701 touchscreen). Pin map taken from pimoroni/presto
 * (boards/presto/presto.h, modules/py_frozen/touch.py) and confirmed on device.
 */
#ifndef _BOARDS_PIMORONI_PRESTO_H
#define _BOARDS_PIMORONI_PRESTO_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)
pico_board_cmake_set(PICO_CYW43_SUPPORTED, 1)

#define PIMORONI_PRESTO

// RP2350B: 48 GPIOs
#define PICO_RP2350A 0

// --- Presto peripherals -----------------------------------------------------
#define PRESTO_LCD_D0        1    // 16 data pins GP1..GP16 (GP17/18 held low)
#define PRESTO_LCD_HSYNC     19
#define PRESTO_LCD_VSYNC     20
#define PRESTO_LCD_DE        21
#define PRESTO_LCD_DOTCLK    22
#define PRESTO_LCD_SPI_CLK   26
#define PRESTO_LCD_SPI_DAT   27
#define PRESTO_LCD_SPI_CS    28
#define PRESTO_BACKLIGHT     45

#define PRESTO_TOUCH_SDA     30
#define PRESTO_TOUCH_SCL     31
#define PRESTO_TOUCH_INT     32
#define PRESTO_TOUCH_ADDR    0x48

#define PRESTO_LED_DATA      33   // 7x WS2812 on the back
#define PRESTO_LED_COUNT     7
#define PRESTO_BUZZER        43   // piezo

#define PRESTO_QWST_SDA      40   // Qw/ST connector (I2C0)
#define PRESTO_QWST_SCL      41

#define PRESTO_PSRAM_CS      47

// --- SDK defaults -------------------------------------------------------------
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 0
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 40
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 41
#endif

#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif

pico_board_cmake_set_default(PICO_FLASH_SIZE_BYTES, (16 * 1024 * 1024))
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

pico_board_cmake_set_default(PICO_RP2350_A2_SUPPORTED, 1)
#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

// Wireless module (RM2 / CYW43439) - same wiring as Pico Plus 2 W
#ifndef CYW43_DEFAULT_PIN_WL_REG_ON
#define CYW43_DEFAULT_PIN_WL_REG_ON 23
#endif
#ifndef CYW43_DEFAULT_PIN_WL_DATA_OUT
#define CYW43_DEFAULT_PIN_WL_DATA_OUT 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_DATA_IN
#define CYW43_DEFAULT_PIN_WL_DATA_IN 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_HOST_WAKE
#define CYW43_DEFAULT_PIN_WL_HOST_WAKE 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_CLOCK
#define CYW43_DEFAULT_PIN_WL_CLOCK 29
#endif
#ifndef CYW43_DEFAULT_PIN_WL_CS
#define CYW43_DEFAULT_PIN_WL_CS 25
#endif
#ifndef CYW43_WL_GPIO_COUNT
#define CYW43_WL_GPIO_COUNT 3
#endif
#ifndef CYW43_WL_GPIO_LED_PIN
#define CYW43_WL_GPIO_LED_PIN 0
#endif

#endif
