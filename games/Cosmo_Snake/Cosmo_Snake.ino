// ===================================================================
//  COSMO SNAKE  -  ARMOUR GRADE / NEBULA
//  Snake for the ATtiny85 "Cosmo" keychain console.
//  10 levels, each one faster and with different walls.
//  Level 10 never ends: play it for the high score.
//
//  LEFT  button: turn left     RIGHT button: turn right
//  (turns are from the snake's point of view)
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 32              // where the high score is saved
#include "nebula.h"

#define COLS 32                 // the field is 32 x 14 cells of 4 pixels
#define ROWS 14
#define GOAL 8                  // stars to eat per level

uint8_t solid[56];              // 1 bit per cell: wall or snake
uint8_t walls[56];              // 1 bit per cell: wall only
uint8_t path[96];               // 2 bits per snake segment: where it went
uint16_t headAt;                // positions in path, 0..383
uint16_t tailAt;
uint8_t headX;
uint8_t headY;
uint8_t tailX;
uint8_t tailY;
uint8_t dir;                    // 0 right, 1 down, 2 left, 3 up
uint8_t turn1;                  // next two turns, so quick taps count
uint8_t turn2;
uint8_t grow;
uint8_t foodX;
uint8_t foodY;
uint8_t eaten;
uint8_t level;
uint8_t pace;
uint16_t score;
uint16_t high;

const uint8_t levelTune[] PROGMEM = { 79, 3, 59, 3, 46, 6, 0 };
const uint8_t overTune[] PROGMEM = { 94, 6, 118, 6, 141, 6, 188, 16, 0 };

// wall pieces: x, y, length, 1 = vertical
const uint8_t pieces[] PROGMEM = {
  10, 7, 12, 0,
  8, 4, 6, 1,
  23, 4, 6, 1,
  13, 4, 6, 0,
  13, 10, 6, 0,
  3, 6, 3, 0,
  26, 7, 3, 0
};
// which pieces each level uses, one bit per piece
const uint8_t levelWalls[] PROGMEM = {
  0x00, 0x01, 0x06, 0x07, 0x18, 0x1E, 0x1F, 0x66, 0x67, 0x7E
};

uint8_t cellByte(uint8_t x, uint8_t y) {
  return y * 4 + (x >> 3);
}

uint8_t isSolid(uint8_t x, uint8_t y) {
  return (solid[cellByte(x, y)] >> (x & 7)) & 1;
}

void addWall(uint8_t x, uint8_t y) {
  uint8_t b = cellByte(x, y);
  walls[b] |= 1 << (x & 7);
  solid[b] |= 1 << (x & 7);
}

// step one cell in direction d
uint8_t stepX(uint8_t x, uint8_t d) {
  if (d == 0) x++;
  if (d == 2) x--;
  return x;
}

uint8_t stepY(uint8_t y, uint8_t d) {
  if (d == 1) y++;
  if (d == 3) y--;
  return y;
}

void remember(uint8_t d) {
  uint8_t b = headAt >> 2;
  uint8_t s = (headAt & 3) * 2;
  path[b] = (path[b] & ~(3 << s)) | (d << s);
  headAt++;
  if (headAt == 384) headAt = 0;
}

void placeHead(uint8_t x, uint8_t y) {
  headX = x;
  headY = y;
  solid[cellByte(x, y)] |= 1 << (x & 7);
}

// random free cell; returns 0 if the whole field is full
uint8_t placeFood(void) {
  uint8_t x = rnd() & 31;
  uint8_t y = rnd() % ROWS;
  for (uint16_t n = 0; n < 448; n++) {
    if (!isSolid(x, y)) {
      foodX = x;
      foodY = y;
      return 1;
    }
    x++;
    if (x == COLS) {
      x = 0;
      y++;
      if (y == ROWS) y = 0;
    }
  }
  return 0;
}

void startLevel(void) {
  for (uint8_t i = 0; i < 56; i++) {
    solid[i] = 0;
    walls[i] = 0;
  }
  for (uint8_t x = 0; x < COLS; x++) {
    addWall(x, 0);
    addWall(x, ROWS - 1);
  }
  for (uint8_t y = 0; y < ROWS; y++) {
    addWall(0, y);
    addWall(COLS - 1, y);
  }
  uint8_t use = pgm_read_byte(levelWalls + level);
  for (uint8_t i = 0; i < 7; i++) {
    if ((use >> i) & 1) {
      const uint8_t* p = pieces + i * 4;
      uint8_t x = pgm_read_byte(p);
      uint8_t y = pgm_read_byte(p + 1);
      for (uint8_t n = pgm_read_byte(p + 2); n; n--) {
        addWall(x, y);
        if (pgm_read_byte(p + 3)) y++;
        else x++;
      }
    }
  }
  headAt = 0;
  tailAt = 0;
  tailX = 3;
  tailY = 2;
  placeHead(3, 2);
  for (uint8_t i = 0; i < 3; i++) {
    remember(0);
    placeHead(headX + 1, 2);
  }
  dir = 0;
  turn1 = 0;
  turn2 = 0;
  grow = 0;
  eaten = 0;
  pace = 0;
  placeFood();
}

// one move; returns 0 when the snake crashes
uint8_t stepSnake(void) {
  if (turn1) {
    dir = (dir + turn1) & 3;
    turn1 = turn2;
    turn2 = 0;
  }
  // the tail moves first, so chasing your own tail is allowed
  if (grow) {
    grow--;
  } else {
    uint8_t d = (path[tailAt >> 2] >> ((tailAt & 3) * 2)) & 3;
    solid[cellByte(tailX, tailY)] &= ~(1 << (tailX & 7));
    tailX = stepX(tailX, d);
    tailY = stepY(tailY, d);
    tailAt++;
    if (tailAt == 384) tailAt = 0;
  }
  uint8_t x = stepX(headX, dir);
  uint8_t y = stepY(headY, dir);
  if (isSolid(x, y)) return 0;
  remember(dir);
  placeHead(x, y);
  if (x == foodX && y == foodY) {
    score += level + 1;
    if (eaten < 255) eaten++;
    grow += 2;
    sfx(70, -8, 4);
    if (!placeFood()) return 0;
  }
  return 1;
}

void drawGame(uint8_t showSnake) {
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      text(0, 0, PSTR("LEVEL"));
      number(0, 36, level + 1, 2);
      if (level < 9) {
        letter(62, '@');
        number(0, 70, GOAL - eaten, 1);
      }
      number(0, 98, score, 5);
    } else {
      uint8_t y = (page - 1) * 2;
      for (uint8_t half = 0; half < 2; half++) {
        for (uint8_t x = 0; x < COLS; x++) {
          uint8_t b = cellByte(x, y);
          uint8_t m = 1 << (x & 7);
          uint8_t a = 0;        // columns 0-2 of the cell
          uint8_t c = 0;        // column 3
          if (walls[b] & m) {
            a = 0x0F;
            c = 0x0F;
          } else if (solid[b] & m) {
            if (showSnake) a = 0x07;
          } else if (x == foodX && y == foodY) {
            // a twinkling star
            a = 0x02;
            if (frame & 8) a = 0x05;
          }
          if (half) {
            a <<= 4;
            c <<= 4;
          }
          uint8_t px = x * 4;
          buf[px] |= a;
          buf[px + 1] |= a;
          buf[px + 2] |= a;
          buf[px + 3] |= c;
          if (showSnake && x == headX && y == headY) {
            // two dark eyes on the side the snake is moving towards
            uint8_t eyes = 0x05;          // left or right: top and bottom
            if (dir == 1) eyes = 0x04;    // down: both bottom corners
            if (dir == 3) eyes = 0x01;    // up: both top corners
            if (half) eyes <<= 4;
            if (dir != 0) buf[px] &= ~eyes;
            if (dir != 2) buf[px + 2] &= ~eyes;
          }
          if (!(solid[b] & m) && x == foodX && y == foodY) {
            uint8_t mid = 0x07;
            if (frame & 8) mid = 0x02;
            if (half) mid <<= 4;
            buf[px + 1] = (buf[px + 1] & ~a) | mid;
          }
        }
        y++;
      }
    }
    sendStrip();
  }
  endFrame();
}

void levelScreen(void) {
  playTune(levelTune);
  for (uint8_t t = 0; t < 55; t++) {
    for (page = 0; page < 8; page++) {
      bigText(1, 34, PSTR("LEVEL"));
      number(4, 58, level + 1, 2);
      if (level == 9) text(6, 28, PSTR("ENDLESS MODE"));
      else if (level) text(6, 46, PSTR("FASTER"));
      sendStrip();
    }
    endFrame();
  }
}

// returns 1 when the level is finished, 0 after a crash
uint8_t playLevel(void) {
  startLevel();
  while (level == 9 || eaten < GOAL) {
    if (pressed) {
      uint8_t t = 1;
      if (pressed & LEFT) t = 3;
      if (turn1) turn2 = t;
      else turn1 = t;
    }
    pace += 14 + level * 3;    // the speed: 14 on level 1, 41 on level 10
    if (pace >= 100) {
      pace -= 100;
      if (!stepSnake()) {
        sfx(60, 12, 12);
        for (uint8_t i = 0; i < 40; i++) drawGame(i & 4);
        return 0;
      }
    }
    drawGame(1);
  }
  return 1;
}

void gameOver(void) {
  uint8_t record = 0;
  if (score > high) {
    high = score;
    saveHigh(high);
    record = 1;
  }
  playTune(overTune);
  uint8_t t = 0;
  while (t < 30 || !pressed) {
    if (t < 255) t++;
    for (page = 0; page < 8; page++) {
      bigText(0, 10, PSTR("GAME OVER"));
      text(3, 25, PSTR("LEVEL"));
      number(3, 91, level + 1, 2);
      text(4, 25, PSTR("SCORE"));
      number(4, 73, score, 5);
      text(5, 25, PSTR("BEST"));
      number(5, 73, high, 5);
      if (record && (frame & 8)) text(7, 34, PSTR("NEW RECORD"));
      sendStrip();
    }
    endFrame();
  }
}

void titleScreen(void) {
  while (1) {
    for (page = 0; page < 8; page++) {
      bigPicture(8, 0, iconArt);
      bigText(0, 52, PSTR("COSMO"));
      bigText(2, 52, PSTR("SNAKE"));
      text(5, 34, PSTR("BEST"));
      number(5, 64, high, 5);
      if (frame & 16) text(7, 31, PSTR("PRESS START"));
      sendStrip();
    }
    endFrame();
    seed += 77;                 // the wait makes each game different
    if (seed == 0) seed = 1;
    if (pressed) return;
  }
}

int main(void) {
  consoleInit();
  high = loadHigh();
  while (1) {
    titleScreen();
    level = 0;
    score = 0;
    levelScreen();
    while (playLevel()) {
      level++;
      levelScreen();
    }
    gameOver();
  }
}
