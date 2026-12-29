// ===================================================================
//  nebula.h - shared engine for ARMOUR GRADE / NEBULA ATtiny85 games
//  Hardware: "Cosmo" keychain console (ATtiny85, SSD1306 128x64, 3 V)
//
//  Talks to the chip directly, so no libraries are needed and it does
//  not depend on which ATtiny85 board package you installed.
//  There is no room for a full screen buffer (1 KB, the chip has 512
//  bytes), so every frame is drawn as 8 strips of 128 x 8 pixels.
// ===================================================================
#ifndef NEBULA_H
#define NEBULA_H
#include <stdint.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <avr/eeprom.h>
#include <avr/cpufunc.h>

// ---- wiring, from the Cosmo schematic (swap LEFT/RIGHT if needed) ----
#define BTN_LEFT  0   // PB0, chip pin 5, high when pressed
#define BUZZER    1   // PB1, chip pin 6
#define BTN_RIGHT 2   // PB2, chip pin 7, high when pressed
#define OLED_SDA  3   // PB3, chip pin 2
#define OLED_SCL  4   // PB4, chip pin 3

#define LEFT  1       // bits used in held / pressed
#define RIGHT 2

uint8_t buf[128];     // the strip being drawn
uint8_t page;         // which strip, 0 (top) to 7
uint8_t frame;        // counts up 30 times a second
uint8_t held;         // buttons down now
uint8_t pressed;      // buttons that went down this frame
uint16_t seed;

uint8_t sndPeriod;
uint8_t sndTime;
int8_t sndSlide;
const uint8_t* tune;

#include "art.h"

// ---- OLED over I2C --------------------------------------------------
void i2cStart(void) {
  PORTB |= _BV(OLED_SDA);
  PORTB |= _BV(OLED_SCL);
  _NOP();
  PORTB &= ~_BV(OLED_SDA);
  _NOP();
  PORTB &= ~_BV(OLED_SCL);
}

void i2cStop(void) {
  PORTB &= ~_BV(OLED_SDA);
  PORTB |= _BV(OLED_SCL);
  _NOP();
  PORTB |= _BV(OLED_SDA);
}

void i2cByte(uint8_t b) {
  for (uint8_t i = 8; i; i--) {
    if (b & 0x80) PORTB |= _BV(OLED_SDA);
    else PORTB &= ~_BV(OLED_SDA);
    PORTB |= _BV(OLED_SCL);
    _NOP();
    PORTB &= ~_BV(OLED_SCL);
    b <<= 1;
  }
  PORTB &= ~_BV(OLED_SDA);      // acknowledge bit
  PORTB |= _BV(OLED_SCL);
  _NOP();
  PORTB &= ~_BV(OLED_SCL);
}

const uint8_t oledInit[] PROGMEM = {
  0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x02,
  0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
};

void sendStrip(void) {
  i2cStart();
  i2cByte(0x78);
  i2cByte(0x00);
  i2cByte(0xB0 + page);
  i2cByte(0x00);
  i2cByte(0x10);
  i2cStop();
  i2cStart();
  i2cByte(0x78);
  i2cByte(0x40);
  for (uint8_t i = 0; i < 128; i++) {
    i2cByte(buf[i]);
    buf[i] = 0;                 // clean for the next strip
  }
  i2cStop();
}

// ---- sound: timer 1 toggles the buzzer pin by itself ----------------
void sfx(uint8_t period, int8_t slide, uint8_t time) {
  tune = 0;
  sndPeriod = period;
  sndSlide = slide;
  sndTime = time;
}

void playTune(const uint8_t* t) {
  tune = t;
  sndTime = 0;
}

void soundStep(void) {
  if (sndTime == 0 && tune) {
    uint8_t p = pgm_read_byte(tune);
    if (p) {
      sndPeriod = p;
      sndSlide = 0;
      sndTime = pgm_read_byte(tune + 1);
      tune += 2;
    } else {
      tune = 0;
    }
  }
  if (sndTime) {
    OCR1A = sndPeriod;
    OCR1C = sndPeriod;
    TCCR1 = 0x97;               // clear on match, toggle PB1, clock/64
    sndPeriod += sndSlide;
    sndTime--;
  } else {
    TCCR1 = 0;
  }
}

// ---- frame timing and buttons ---------------------------------------
void endFrame(void) {
  while (!(TIFR & _BV(OCF0A))) { }
  TIFR = _BV(OCF0A);
  frame++;
  soundStep();
  uint8_t now = 0;
  uint8_t pins = PINB;
  if (pins & _BV(BTN_LEFT)) now |= LEFT;
  if (pins & _BV(BTN_RIGHT)) now |= RIGHT;
  pressed = now & ~held;
  held = now;
}

uint8_t rnd(void) {
  seed ^= seed << 7;
  seed ^= seed >> 9;
  seed ^= seed << 8;
  return seed;
}

// ---- drawing --------------------------------------------------------
// OR one column of 8 pixels into the strip, clipped to the screen
void put(int16_t x, uint8_t bits) {
  if (x >= 0 && x < 128) buf[x] |= bits;
}

// sprite of w columns, 8 or 16 pixels tall, at any position
void sprite(int16_t x, int16_t y, const uint8_t* s, uint8_t w, uint8_t tall) {
  int16_t top = page * 8 - y;
  if (top <= -8 || top >= 16) return;
  for (uint8_t i = 0; i < w; i++) {
    uint16_t v = pgm_read_byte(s + i);
    if (tall) v |= (uint16_t)pgm_read_byte(s + w + i) << 8;
    if (top < 0) v <<= -top;
    else v >>= top;
    put(x + i, v);
  }
}

// solid bar, w wide, "bits" is its column pattern
void bar(int16_t x, int16_t y, uint8_t w, uint8_t bits) {
  int16_t top = page * 8 - y;
  if (top <= -8 || top >= 8) return;
  uint8_t v = bits;
  if (top < 0) v <<= -top;
  else v >>= top;
  for (uint8_t i = 0; i < w; i++) put(x + i, v);
}

// 16x16 picture shown at double size. Only the left half is stored.
void bigPicture(int16_t x, int16_t y, const uint8_t* s) {
  int16_t top = page * 8 - y;
  if (top <= -8 || top >= 32) return;
  for (uint8_t i = 0; i < 16; i++) {
    uint8_t c = i;
    if (c > 7) c = 15 - c;
    uint16_t v = pgm_read_byte(s + c) | (uint16_t)pgm_read_byte(s + 8 + c) << 8;
    uint8_t bits = 0;
    for (uint8_t b = 0; b < 8; b++) {
      int8_t r = top + b;
      if (r >= 0 && r < 32) {
        if ((v >> (r >> 1)) & 1) bits |= 1 << b;
      }
    }
    put(x + i * 2, bits);
    put(x + i * 2 + 1, bits);
  }
}

void letter(uint8_t x, uint8_t c) {
  if (c < 48) return;
  const uint8_t* g = font + (c - 48) * 5;
  for (uint8_t i = 0; i < 5; i++) put(x + i, pgm_read_byte(g + i));
}

void text(uint8_t row, uint8_t x, const char* s) {
  if (row != page) return;
  uint8_t c = pgm_read_byte(s);
  while (c) {
    letter(x, c);
    x += 6;
    s++;
    c = pgm_read_byte(s);
  }
}

void bigText(uint8_t row, uint8_t x, const char* s) {
  uint8_t half = page - row;
  if (half > 1) return;
  uint8_t c = pgm_read_byte(s);
  while (c) {
    if (c >= 48) {
      const uint8_t* g = font + (c - 48) * 5;
      for (uint8_t i = 0; i < 5; i++) {
        uint8_t v = pgm_read_byte(g + i);
        if (half) v >>= 4;
        uint8_t d = 0;
        if (v & 1) d |= 0x03;
        if (v & 2) d |= 0x0C;
        if (v & 4) d |= 0x30;
        if (v & 8) d |= 0xC0;
        put(x + i * 2, d);
        put(x + i * 2 + 1, d);
      }
    }
    x += 12;
    s++;
    c = pgm_read_byte(s);
  }
}

void number(uint8_t row, uint8_t x, uint16_t v, uint8_t digits) {
  if (row != page) return;
  while (digits) {
    digits--;
    letter(x + digits * 6, 48 + v % 10);
    v /= 10;
  }
}

// ---- saved high score -----------------------------------------------
uint16_t loadHigh(void) {
  uint16_t v = eeprom_read_word((const uint16_t*)EE_ADDR);
  if (v == 0xFFFF) v = 0;       // blank chip
  return v;
}

void saveHigh(uint16_t v) {
  eeprom_update_word((uint16_t*)EE_ADDR, v);
}

// ---- start-up -------------------------------------------------------
const uint8_t bootTune[] PROGMEM = { 118, 4, 79, 4, 59, 4, 46, 10, 0 };

void bootLogo(void) {
  playTune(bootTune);
  for (uint8_t t = 0; t < 90; t++) {
    for (page = 0; page < 8; page++) {
      if (page < 5) {
        for (uint8_t i = 0; i < 46; i++) {
          if (i < t * 3) put(41 + i, pgm_read_byte(logo + page * 46 + i));
        }
      }
      if (t > 16) text(6, 28, PSTR("ARMOUR GRADE"));
      sendStrip();
    }
    endFrame();
    if (t > 20 && pressed) return;
  }
}

void consoleInit(void) {
  CLKPR = _BV(CLKPCE);          // run at the full 8 MHz even if the
  CLKPR = 0;                    // divide-by-8 fuse is still set
  DDRB = _BV(BUZZER) | _BV(OLED_SDA) | _BV(OLED_SCL);
  PORTB = _BV(OLED_SDA) | _BV(OLED_SCL);
  TCCR0A = _BV(WGM01);          // timer 0: 8 MHz / 1024 / 256 = 30 fps
  TCCR0B = 0x05;
  OCR0A = 255;
  TIMSK = 0;
  for (uint8_t i = 0; i < 6; i++) endFrame();   // let the OLED power up
  i2cStart();
  i2cByte(0x78);
  i2cByte(0x00);
  for (uint8_t i = 0; i < sizeof(oledInit); i++) i2cByte(pgm_read_byte(oledInit + i));
  i2cStop();
  seed = 0xACE1;
  bootLogo();
}
#endif
