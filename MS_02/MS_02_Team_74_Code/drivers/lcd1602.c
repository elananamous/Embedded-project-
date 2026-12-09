/*
 * lcd1602.c - 16x2 I2C character LCD driver (see lcd1602.h).
 */
#include "lcd1602.h"
#include "pico/stdlib.h"

#define LCD_I2C_HZ        100000u   /* PCF8574 is only rated for 100 kHz */
#define LCD_I2C_TIMEOUT   2000u     /* us; a missing LCD must never hang the loop */

/* PCF8574 pin bits */
#define BIT_RS   0x01
#define BIT_EN   0x04
#define BIT_BL   0x08

/* HD44780 commands */
#define CMD_CLEAR         0x01
#define CMD_ENTRY_MODE    0x06      /* cursor moves right, no display shift */
#define CMD_DISPLAY_ON    0x0C      /* display on, cursor off, blink off    */
#define CMD_FUNCTION_SET  0x28      /* 4-bit bus, 2 lines, 5x8 font         */
#define CMD_SET_DDRAM     0x80

static const uint8_t ROW_START[LCD_ROWS] = { 0x00, 0x40 };

/* Probe an address: a 1-byte write is ACKed only if a device is there. */
static bool lcd_probe(i2c_inst_t *i2c, uint8_t addr) {
    uint8_t off = 0;
    return i2c_write_timeout_us(i2c, addr, &off, 1, false, LCD_I2C_TIMEOUT) == 1;
}

/* Send one nibble (already in the upper 4 bits) with RS = mode.
 * The three bytes go out in one I2C transaction: data, data+EN, data.
 * Each byte takes ~90 us on the bus, far longer than the 450 ns EN pulse
 * and the 37 us command time the LCD needs. */
static void lcd_write_nibble(lcd1602_t *lcd, uint8_t nibble, uint8_t mode) {
    uint8_t d = (uint8_t)(nibble & 0xF0) | mode | lcd->backlight;
    uint8_t seq[3] = { d, (uint8_t)(d | BIT_EN), d };
    i2c_write_timeout_us(lcd->i2c, lcd->addr, seq, 3, false, LCD_I2C_TIMEOUT);
}

static void lcd_send(lcd1602_t *lcd, uint8_t value, uint8_t mode) {
    lcd_write_nibble(lcd, value & 0xF0, mode);
    lcd_write_nibble(lcd, (uint8_t)(value << 4), mode);
}

static void lcd_command(lcd1602_t *lcd, uint8_t cmd) { lcd_send(lcd, cmd, 0); }
static void lcd_data(lcd1602_t *lcd, uint8_t ch)     { lcd_send(lcd, ch, BIT_RS); }

bool lcd_init(lcd1602_t *lcd, i2c_inst_t *i2c, uint sda, uint scl, uint8_t addr) {
    lcd->i2c = i2c;
    lcd->backlight = BIT_BL;
    lcd->present = false;

    i2c_init(i2c, LCD_I2C_HZ);
    gpio_set_function(sda, GPIO_FUNC_I2C);
    gpio_set_function(scl, GPIO_FUNC_I2C);
    /* The backpack usually has its own pull-ups; these help if it doesn't. */
    gpio_pull_up(sda);
    gpio_pull_up(scl);

    if (addr != 0) {
        if (lcd_probe(i2c, addr)) lcd->addr = addr;
        else return false;
    } else if (lcd_probe(i2c, 0x27)) {
        lcd->addr = 0x27;
    } else if (lcd_probe(i2c, 0x3F)) {
        lcd->addr = 0x3F;
    } else {
        return false;
    }
    lcd->present = true;

    /* HD44780 power-on sequence for 4-bit mode (datasheet figure 24):
     * the controller may be in 8-bit mode or half-way through a byte, so
     * send "8-bit" three times to resynchronise, then switch to 4-bit. */
    sleep_ms(50);
    lcd_write_nibble(lcd, 0x30, 0); sleep_ms(5);
    lcd_write_nibble(lcd, 0x30, 0); sleep_us(150);
    lcd_write_nibble(lcd, 0x30, 0); sleep_us(150);
    lcd_write_nibble(lcd, 0x20, 0); sleep_us(150);

    lcd_command(lcd, CMD_FUNCTION_SET);
    lcd_command(lcd, CMD_DISPLAY_ON);
    lcd_clear(lcd);
    lcd_command(lcd, CMD_ENTRY_MODE);
    return true;
}

bool lcd_is_present(const lcd1602_t *lcd) { return lcd->present; }

void lcd_clear(lcd1602_t *lcd) {
    if (!lcd->present) return;
    lcd_command(lcd, CMD_CLEAR);
    sleep_ms(2);                       /* clear is the one slow command (1.52 ms) */
}

void lcd_set_cursor(lcd1602_t *lcd, uint8_t col, uint8_t row) {
    if (!lcd->present) return;
    if (row >= LCD_ROWS) row = LCD_ROWS - 1;
    if (col >= LCD_COLS) col = LCD_COLS - 1;
    lcd_command(lcd, (uint8_t)(CMD_SET_DDRAM | (ROW_START[row] + col)));
}

void lcd_print(lcd1602_t *lcd, const char *s) {
    if (!lcd->present) return;
    while (*s) lcd_data(lcd, (uint8_t)*s++);
}

/* Overwrite a whole row, padding with spaces. Avoids lcd_clear(), so
 * text refreshed many times per second does not flicker. */
void lcd_print_line(lcd1602_t *lcd, uint8_t row, const char *s) {
    if (!lcd->present) return;
    lcd_set_cursor(lcd, 0, row);
    for (uint8_t i = 0; i < LCD_COLS; i++) {
        lcd_data(lcd, (uint8_t)(*s ? *s++ : ' '));
    }
}

void lcd_set_backlight(lcd1602_t *lcd, bool on) {
    if (!lcd->present) return;
    lcd->backlight = on ? BIT_BL : 0;
    uint8_t b = lcd->backlight;
    i2c_write_timeout_us(lcd->i2c, lcd->addr, &b, 1, false, LCD_I2C_TIMEOUT);
}
