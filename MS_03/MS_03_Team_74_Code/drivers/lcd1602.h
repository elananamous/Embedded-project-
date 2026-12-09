/*
 * lcd1602.h - 16x2 character LCD (HD44780) behind a PCF8574 I2C backpack.
 *
 * The backpack turns one I2C byte into 8 output pins:
 *   P0 = RS, P1 = RW, P2 = EN, P3 = backlight, P4..P7 = LCD data D4..D7
 * so the LCD runs in 4-bit mode: every byte is sent as two nibbles,
 * each latched by a high->low pulse on EN.
 *
 * The backpack address is 0x27 (PCF8574) or 0x3F (PCF8574A). Pass 0 to
 * lcd_init() to probe both and use whichever answers.
 */
#ifndef LCD1602_H
#define LCD1602_H

#include <stdbool.h>
#include <stdint.h>
#include "hardware/i2c.h"

#define LCD_COLS  16
#define LCD_ROWS  2

typedef struct {
    i2c_inst_t *i2c;
    uint8_t     addr;        /* 7-bit I2C address actually in use       */
    uint8_t     backlight;   /* 0x08 when on, 0x00 when off             */
    bool        present;     /* false if nothing answered at init time  */
} lcd1602_t;

/* Set up the I2C bus and the LCD. addr = 0 -> auto-detect 0x27 / 0x3F.
 * Returns false (and every other call becomes a no-op) if no LCD answers. */
bool lcd_init(lcd1602_t *lcd, i2c_inst_t *i2c, uint sda, uint scl, uint8_t addr);

bool lcd_is_present(const lcd1602_t *lcd);
void lcd_clear(lcd1602_t *lcd);                          /* slow (~2 ms) */
void lcd_set_cursor(lcd1602_t *lcd, uint8_t col, uint8_t row);
void lcd_print(lcd1602_t *lcd, const char *s);           /* at the cursor */
void lcd_print_line(lcd1602_t *lcd, uint8_t row, const char *s); /* whole row, padded: no flicker */
void lcd_set_backlight(lcd1602_t *lcd, bool on);

#endif /* LCD1602_H */
