// ===================================================================
//  PRISM RAIDER  -  ARMOUR GRADE
//  Tank raid for the ATtiny85 "Cosmo" keychain console.
//  10 mazes. Smash every reactor: they keep building enemy tanks.
//  Prisms bend shots round corners, yours and theirs.
//
//  LEFT  button: turn left     RIGHT button: turn right
//  BOTH  buttons: stop and shoot (hold for rapid fire)
//  The tank drives by itself. Turns are from the tank's point of view.
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 80              // where the high score is saved
#include "nebula.h"

#define ROCK 1                  // what a map cell can hold
#define CRATE 2
#define REACTOR 3               // hits taken are kept in the upper bits
#define PRISM_A 4               // leans like /
#define PRISM_B 5               // leans like the other way
#define KIT 6
#define START 7

#define TANKS 5                 // number 0 is the player
#define SHOTS 6                 // 0 and 1 are the player's
#define BLASTS 4

uint8_t cells[112];               // 16 x 7 cells of 8 pixels
uint8_t tankKind[TANKS];        // 0 none, 1 player, 2 scout, 3 heavy, 4 hunter
uint8_t tankX[TANKS];
uint8_t tankY[TANKS];
uint8_t tankDir[TANKS];         // 0 right, 1 down, 2 left, 3 up
uint8_t tankHp[TANKS];
uint8_t tankWait[TANKS];
uint8_t shotDir[SHOTS];         // direction + 1, 0 = free
uint8_t shotX[SHOTS];
uint8_t shotY[SHOTS];
uint8_t blastX[BLASTS];
uint8_t blastY[BLASTS];
uint8_t blastT[BLASTS];
uint8_t want;                   // direction the player asked for
uint8_t tap;                    // button waiting to become a turn
uint8_t tapT;
uint8_t both;
uint8_t reload;
uint8_t safe;
uint8_t startX;
uint8_t startY;
uint8_t reactors;
uint8_t buildT;
uint8_t ticks;
uint8_t lives;
uint8_t level;
uint16_t score;
uint16_t high;

const uint8_t levelTune[] PROGMEM = { 94, 3, 70, 3, 94, 3, 52, 7, 0 };
const uint8_t doneTune[] PROGMEM = { 70, 4, 59, 4, 52, 4, 46, 4, 34, 12, 0 };
const uint8_t overTune[] PROGMEM = { 79, 6, 105, 6, 125, 6, 210, 16, 0 };

// step one cell or pixel in direction d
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

// can a tank drive into this cell? off the map wraps to a big number
uint8_t isOpen(uint8_t cx, uint8_t cy) {
  if (cx > 15 || cy > 6) return 0;
  uint8_t c = cells[cy * 16 + cx];
  return c == 0 || c == KIT;
}

uint8_t onGrid(uint8_t i) {
  return ((tankX[i] | tankY[i]) & 7) == 0;
}

uint8_t gap(uint8_t a, uint8_t b) {
  if (a > b) return a - b;
  return b - a;
}

void blast(uint8_t x, uint8_t y) {
  for (uint8_t i = 0; i < BLASTS; i++) {
    if (blastT[i] == 0 || i == BLASTS - 1) {
      blastX[i] = x;
      blastY[i] = y;
      blastT[i] = 14;
      return;
    }
  }
}

// drive one pixel; returns 0 when something is in the way
uint8_t drive(uint8_t i) {
  uint8_t d = tankDir[i];
  if (onGrid(i)) {
    if (!isOpen(stepX(tankX[i] >> 3, d), stepY(tankY[i] >> 3, d))) return 0;
  }
  uint8_t x = stepX(tankX[i], d);
  uint8_t y = stepY(tankY[i], d);
  for (uint8_t j = 0; j < TANKS; j++) {
    if (j != i && tankKind[j]) {
      // only tanks in front block the way, so two can never lock together
      uint8_t before = gap(tankX[i], tankX[j]) + gap(tankY[i], tankY[j]);
      uint8_t after = gap(x, tankX[j]) + gap(y, tankY[j]);
      if (after < before && gap(x, tankX[j]) < 8 && gap(y, tankY[j]) < 8) return 0;
    }
  }
  tankX[i] = x;
  tankY[i] = y;
  return 1;
}

void shoot(uint8_t s, uint8_t i) {
  if (shotDir[s]) return;
  shotDir[s] = tankDir[i] + 1;
  shotX[s] = tankX[i] + 4;
  shotY[s] = tankY[i] + 4;
}

void hurtPlayer(void) {
  if (safe) return;
  tankHp[0]--;
  safe = 50;
  sfx(150, 6, 10);
  if (tankHp[0] == 0) {
    tankKind[0] = 0;
    blast(tankX[0], tankY[0]);
    sfx(90, 8, 20);
    lives--;
    safe = 45;                  // time until the next tank arrives
  }
}

void hitReactor(uint8_t c, uint8_t x, uint8_t y) {
  cells[c] += 8;
  sfx(50, 10, 5);
  if ((cells[c] >> 3) > 2 + (level >> 2)) {
    cells[c] = 0;
    reactors--;
    score += 50;
    blast(x, y);
    sfx(120, 7, 18);
  }
}

// one pixel of flight; returns 0 when the shot is used up
uint8_t flyShot(uint8_t s) {
  uint8_t d = shotDir[s] - 1;
  uint8_t x = stepX(shotX[s], d);
  uint8_t y = stepY(shotY[s], d);
  if (x > 127 || y > 55) return 0;
  shotX[s] = x;
  shotY[s] = y;
  uint8_t c = (y >> 3) * 16 + (x >> 3);
  uint8_t k = cells[c] & 7;
  if (k == ROCK) return 0;
  if (k == CRATE) {
    cells[c] = 0;
    if ((rnd() & 7) == 0) cells[c] = KIT;
    if (s < 2) {
      score++;
      sfx(180, 9, 3);
    }
    return 0;
  }
  if (k == REACTOR) {
    if (s < 2) hitReactor(c, x & 0xF8, y & 0xF8);
    return 0;
  }
  if ((x & 7) == 4 && (y & 7) == 4) {
    if (k == PRISM_A) shotDir[s] = 4 - d;
    if (k == PRISM_B) shotDir[s] = (d ^ 1) + 1;
  }
  uint8_t from = 0;             // the player's shots test tanks 1 and up
  uint8_t to = 1;
  if (s < 2) {
    from = 1;
    to = TANKS;
  }
  for (uint8_t i = from; i < to; i++) {
    uint8_t dx = x - tankX[i];
    uint8_t dy = y - tankY[i];
    if (tankKind[i] && dx < 8 && dy < 8) {
      if (i == 0) {
        hurtPlayer();
      } else {
        tankHp[i]--;
        sfx(60, 12, 4);
        if (tankHp[i] == 0) {
          score += tankKind[i] * 5;
          tankKind[i] = 0;
          blast(tankX[i], tankY[i]);
          sfx(100, 9, 10);
        }
      }
      return 0;
    }
  }
  return 1;
}

void moveShots(void) {
  for (uint8_t s = 0; s < SHOTS; s++) {
    uint8_t n = 2;
    if (s < 2) n = 4;
    while (n && shotDir[s]) {
      if (!flyShot(s)) shotDir[s] = 0;
      n--;
    }
  }
}

void turnTo(uint8_t b) {
  if (b & LEFT) want = (want + 3) & 3;
  else want = (want + 1) & 3;
}

void movePlayer(void) {
  if (safe) safe--;
  if (reload) reload--;
  if (tankKind[0] == 0) {
    if (safe == 0 && lives) {
      tankKind[0] = 1;
      tankHp[0] = 3;
      tankX[0] = startX;
      tankY[0] = startY;
      tankDir[0] = 0;
      want = 0;
      safe = 60;
    }
    return;
  }

  // a tap becomes a turn after 3 frames, or as soon as it is let go,
  // which leaves time for the other thumb when you want to shoot
  if (held == 0) both = 0;
  if (held == 3) {
    both = 1;
    tap = 0;
  } else if (!both) {
    if (pressed) {
      if (tap) turnTo(tap);
      tap = pressed;
      tapT = 4;
    }
    if (tap) {
      tapT--;
      if (tapT == 0 || held == 0) {
        turnTo(tap);
        tap = 0;
      }
    }
  }

  uint8_t d = tankDir[0];
  if (want != d) {
    // just passed the corner? step back to it, so late taps still count
    uint8_t past = (tankX[0] | tankY[0]) & 7;
    if (d > 1) past = (8 - past) & 7;
    if (past < 4) {
      uint8_t back = (d + 2) & 3;
      while (past) {
        tankX[0] = stepX(tankX[0], back);
        tankY[0] = stepY(tankY[0], back);
        past--;
      }
    }
    if (onGrid(0) || want == ((d + 2) & 3)) tankDir[0] = want;
  }

  if (held == 3) {
    if (reload == 0) {
      uint8_t s = 0;
      if (shotDir[0]) s = 1;
      if (shotDir[s] == 0) {
        shoot(s, 0);
        reload = 7;
        sfx(40, 9, 4);
      }
    }
  } else if (!both) {
    drive(0);
  }

  uint8_t c = ((tankY[0] + 4) >> 3) * 16 + ((tankX[0] + 4) >> 3);
  if (cells[c] == KIT) {
    cells[c] = 0;
    if (tankHp[0] < 3) tankHp[0]++;
    score += 5;
    sfx(80, -6, 8);
  }
}

// direction from tank i towards the player, along the longer way
uint8_t towards(uint8_t i) {
  if (gap(tankX[i], tankX[0]) > gap(tankY[i], tankY[0])) {
    if (tankX[i] < tankX[0]) return 0;
    return 2;
  }
  if (tankY[i] < tankY[0]) return 1;
  return 3;
}

void moveEnemies(void) {
  for (uint8_t i = 1; i < TANKS; i++) {
    uint8_t k = tankKind[i];
    if (k) {
      if (tankWait[i]) tankWait[i]--;
      uint8_t go = ticks & 1;                 // heavy: half speed
      if (k != 3) go = (ticks & 3) != 0;      // others: three quarters
      if (go) {
        if (onGrid(i)) {
          uint8_t r = rnd() & 15;
          uint8_t keen = 3 + (level >> 2);
          if (k == 4) keen = 9;
          if (r < keen) tankDir[i] = towards(i);
          else if (r > 13) tankDir[i] = rnd() & 3;
        }
        if (!drive(i)) {
          if (onGrid(i)) tankDir[i] = rnd() & 3;
          else tankDir[i] = (tankDir[i] + 2) & 3;
        }
      }
      if (tankWait[i] == 0 && tankKind[0]) {
        uint8_t lined = gap(tankX[i], tankX[0]) < 7 || gap(tankY[i], tankY[0]) < 7;
        if ((lined && tankDir[i] == towards(i)) || (rnd() & 63) == 0) {
          shoot(i + 1, i);
          tankWait[i] = 70 - level * 3;
        }
      }
    }
  }
}

// a reactor with a free side builds a new tank now and then
void buildTank(void) {
  if (buildT) {
    buildT--;
    return;
  }
  buildT = 20;                  // try again soon if there is no room
  uint8_t slot = 0;
  uint8_t top = 2 + (level >> 2);
  for (uint8_t i = 1; i <= top; i++) {
    if (tankKind[i] == 0) slot = i;
  }
  if (slot == 0) return;
  uint8_t c = rnd() % 112;
  for (uint8_t n = 0; n < 112; n++) {
    if ((cells[c] & 7) == REACTOR) {
      for (uint8_t d = 0; d < 4; d++) {
        uint8_t cx = stepX(c & 15, d);
        uint8_t cy = stepY(c >> 4, d);
        if (isOpen(cx, cy)) {
          uint8_t x = cx * 8;
          uint8_t y = cy * 8;
          uint8_t clear = 1;
          for (uint8_t i = 0; i < TANKS; i++) {
            if (tankKind[i] && gap(x, tankX[i]) < 12 && gap(y, tankY[i]) < 12) clear = 0;
          }
          if (clear) {
            uint8_t k = 2;
            uint8_t r = rnd() % 10;
            if (level > 1 && r < 3) k = 3;
            if (level > 3 && r > 9 - (level >> 1)) k = 4;
            tankKind[slot] = k;
            tankX[slot] = x;
            tankY[slot] = y;
            tankDir[slot] = d;
            tankHp[slot] = 1;
            if (k == 3) tankHp[slot] = 3;
            tankWait[slot] = 40;
            buildT = 130 - level * 7;
            return;
          }
        }
      }
    }
    c++;
    if (c == 112) c = 0;
  }
}

void startLevel(void) {
  reactors = 0;
  const uint8_t* p = levels + level * 56;
  for (uint8_t c = 0; c < 112; c++) {
    uint8_t v = pgm_read_byte(p + (c >> 1));
    if (c & 1) v >>= 4;
    v &= 7;
    if (v == REACTOR) reactors++;
    if (v == START) {
      startX = (c & 15) * 8;
      startY = (c >> 4) * 8;
      v = 0;
    }
    cells[c] = v;
  }
  for (uint8_t i = 0; i < TANKS; i++) tankKind[i] = 0;
  for (uint8_t i = 0; i < SHOTS; i++) shotDir[i] = 0;
  for (uint8_t i = 0; i < BLASTS; i++) blastT[i] = 0;
  safe = 0;
  tap = 0;
  both = 0;
  reload = 0;
  buildT = 30;
  ticks = 0;
}

void drawGame(void) {
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      letter(0, 'L');
      number(0, 7, level + 1, 2);
      letter(26, ':');
      number(0, 33, lives, 1);
      if (tankKind[0]) {
        for (uint8_t i = 0; i < tankHp[0]; i++) bar(46 + i * 5, 1, 4, 0x1F);
      }
      sprite(68, 0, cellArt + 16, 8, 0);
      number(0, 79, reactors, 1);
      number(0, 98, score, 5);
    } else {
      uint8_t c = (page - 1) * 16;
      for (uint8_t x = 0; x < 128; x += 8) {
        uint8_t v = cells[c] & 7;
        if (v) {
          const uint8_t* s = cellArt + (v - 1) * 8;
          if (v == REACTOR && (ticks & 16)) s = cellArt + 48;
          sprite(x, page * 8, s, 8, 0);
        }
        c++;
      }
      for (uint8_t i = 0; i < TANKS; i++) {
        uint8_t k = tankKind[i];
        if (k && !(i == 0 && (safe & 2))) {
          sprite(tankX[i], tankY[i] + 8, tankArt + (k - 1) * 32 + tankDir[i] * 8, 8, 0);
        }
      }
      for (uint8_t i = 0; i < SHOTS; i++) {
        if (shotDir[i]) bar(shotX[i] - 1, shotY[i] + 7, 2, 3);
      }
      for (uint8_t i = 0; i < BLASTS; i++) {
        if (blastT[i]) {
          const uint8_t* s = blastArt;
          if (blastT[i] < 8) s += 8;
          sprite(blastX[i], blastY[i] + 8, s, 8, 0);
        }
      }
    }
    sendStrip();
  }
  endFrame();
}

void levelScreen(void) {
  playTune(levelTune);
  for (uint8_t t = 0; t < 60; t++) {
    for (page = 0; page < 8; page++) {
      bigText(1, 22, PSTR("MAZE"));
      number(2, 82, level + 1, 2);
      text(5, 22, PSTR("SMASH"));
      number(5, 58, reactors, 1);
      text(5, 70, PSTR("REACTORS"));
      sendStrip();
    }
    endFrame();
  }
}

// returns 1 when all reactors are gone, 0 when no tanks are left
uint8_t playLevel(void) {
  startLevel();
  levelScreen();
  uint8_t after = 0;
  while (after < 45) {
    ticks++;
    movePlayer();
    if (reactors) {
      moveEnemies();
      buildTank();
    } else {
      // no power: the last enemy tanks blow up one by one
      if (after == 0) playTune(doneTune);
      safe = 60;
      uint8_t i = after >> 3;
      if (i && i < TANKS && tankKind[i]) {
        tankKind[i] = 0;
        blast(tankX[i], tankY[i]);
        score += 5;
      }
      after++;
    }
    moveShots();
    for (uint8_t i = 0; i < BLASTS; i++) {
      if (blastT[i]) blastT[i]--;
    }
    drawGame();
    if (lives == 0 && safe == 0) return 0;
  }
  score += tankHp[0] * 10;      // bonus for unused armour
  return 1;
}

void gameOver(uint8_t won) {
  uint8_t record = 0;
  if (score > high) {
    high = score;
    saveHigh(high);
    record = 1;
  }
  if (won) playTune(doneTune);
  else playTune(overTune);
  uint8_t t = 0;
  while (t < 30 || !pressed) {
    if (t < 255) t++;
    for (page = 0; page < 8; page++) {
      if (won) {
        bigText(0, 22, PSTR("VICTORY"));
        text(3, 13, PSTR("ALL REACTORS DOWN"));
      } else {
        bigText(0, 10, PSTR("GAME OVER"));
        text(3, 25, PSTR("MAZE"));
        number(3, 91, level + 1, 2);
      }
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
      bigText(0, 52, PSTR("PRISM"));
      bigText(2, 52, PSTR("RAIDER"));
      text(5, 34, PSTR("BEST"));
      number(5, 64, high, 5);
      if (level) {
        text(7, 1, PSTR("< MAZE"));
        number(7, 40, level + 1, 2);
        text(7, 85, PSTR("NEW >"));
      } else if (frame & 16) {
        text(7, 31, PSTR("PRESS START"));
      }
      sendStrip();
    }
    endFrame();
    seed += 77;                 // the wait makes each game different
    if (seed == 0) seed = 1;
    if (pressed) {
      if (pressed & RIGHT) level = 0;
      return;
    }
  }
}

int main(void) {
  consoleInit();
  high = loadHigh();
  while (1) {
    titleScreen();
    score = 0;
    lives = 4;
    uint8_t won = 0;
    while (!won && playLevel()) {
      if (level == 9) won = 1;
      else level++;
    }
    gameOver(won);
    if (won) level = 0;
  }
}
