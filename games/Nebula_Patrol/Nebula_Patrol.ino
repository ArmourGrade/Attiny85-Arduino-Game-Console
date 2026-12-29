// ===================================================================
//  NEBULA PATROL  -  ARMOUR GRADE / NEBULA
//  Space shooter for the ATtiny85 "Cosmo" keychain console.
//  10 sectors, 4 kinds of creature, falling rocks and 3 guardians.
//
//  LEFT / RIGHT button: fly left / right
//  BOTH buttons:        shoot (keep them down for rapid fire)
//  A nova pulse goes off by itself when you are hit, clears the
//  screen and saves the life. You start with two.
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 48              // where the high score is saved
#include "nebula.h"

#define SHIP_Y 55
#define FOES 7
#define SHOTS 8
#define BULLETS 6
#define MAX_LIVES 5

// foe types; each one flies its own way
#define MOTH  1                 // weaves down
#define MANTA 2                 // swoops across in a wide U
#define JELLY 3                 // drifts down in loops and spits
#define DART  4                 // waits, then dives at you
#define ROCK  5                 // falls, takes three hits
#define BOOM  6

uint8_t level;
uint8_t lives;
uint8_t pulses;
uint8_t flash;                  // frames of pulse effect left
uint8_t twin;                   // double shot
uint8_t safe;
uint8_t reload;
uint8_t run;                    // frames since the ship started moving
uint8_t shipX;
uint8_t ticks;
uint16_t score;
uint16_t high;
uint8_t toSpawn;
uint8_t spawnWait;
uint8_t kills;

int16_t foeX[FOES];
int16_t foeY[FOES];
uint8_t foeType[FOES];
uint8_t foeHp[FOES];
uint8_t foeT[FOES];             // time along its flight path
uint8_t foeHome[FOES];

uint8_t shotX[SHOTS];
uint8_t shotY[SHOTS];           // 0 = free

int16_t bulX[BULLETS];
uint8_t bulY[BULLETS];          // 0 = free
int8_t bulDX[BULLETS];

uint8_t giftX;
uint8_t giftY;                  // 0 = none
uint8_t giftKind;

uint8_t bossHp;
uint8_t bossHit;
int16_t bossX;
int16_t bossY;

const uint8_t startTune[] PROGMEM = { 141, 3, 118, 3, 94, 3, 70, 8, 0 };
const uint8_t bossTune[] PROGMEM = { 188, 6, 177, 6, 188, 6, 177, 6, 141, 9, 0 };
const uint8_t overTune[] PROGMEM = { 94, 6, 105, 6, 126, 6, 211, 16, 0 };
const uint8_t winTune[] PROGMEM = { 141, 4, 118, 4, 94, 4, 70, 8, 94, 4, 70, 4, 59, 18, 0 };

// 0..31..0 over 64 steps
uint8_t swing(uint8_t t) {
  t &= 63;
  if (t > 31) t = 63 - t;
  return t;
}

void enemyFire(int16_t x, int16_t y, int8_t dx) {
  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulY[i] == 0) {
      bulX[i] = x;
      bulY[i] = y;
      bulDX[i] = dx;
      return;
    }
  }
}

void shoot(uint8_t x) {
  for (uint8_t i = 0; i < SHOTS; i++) {
    if (shotY[i] == 0) {
      shotX[i] = x;
      shotY[i] = SHIP_Y - 3;
      return;
    }
  }
}

void clearField(void) {
  for (uint8_t i = 0; i < FOES; i++) foeType[i] = 0;
  for (uint8_t i = 0; i < SHOTS; i++) shotY[i] = 0;
  for (uint8_t i = 0; i < BULLETS; i++) bulY[i] = 0;
  giftY = 0;
}

void killFoe(uint8_t i) {
  foeType[i] = BOOM;
  foeT[i] = 8;
  score += 10;
  kills++;
  sfx(110, 14, 6);
  if (kills % 12 == 0 && giftY == 0) {
    giftX = 0;                  // keep the box on the screen
    if (foeX[i] > 0) giftX = foeX[i];
    if (foeX[i] > 120) giftX = 120;
    giftY = 10;
    giftKind = (kills / 12) % 3;
  }
}

void hurt(void) {
  if (safe) return;
  if (pulses) {                 // a nova pulse saves the ship
    pulses--;
    safe = 45;
    flash = 12;
    for (uint8_t i = 0; i < BULLETS; i++) bulY[i] = 0;
    for (uint8_t i = 0; i < FOES; i++) {
      if (foeType[i] && foeType[i] != BOOM) killFoe(i);
    }
    sfx(20, 14, 12);
    return;
  }
  if (lives) lives--;
  safe = 60;
  twin = 0;
  sfx(60, 12, 10);
}

void moveShip(void) {
  ticks++;
  if (safe) safe--;
  if (reload) reload--;
  if (flash) flash--;

  if (held == (LEFT | RIGHT)) { // both: hold still and shoot
    run = 0;
    if (reload == 0) {
      reload = 6;
      if (twin) {
        shoot(shipX);
        shoot(shipX + 7);
      } else {
        shoot(shipX + 4);
      }
      if (tune == 0) sfx(35, 7, 3);
    }
  } else if (held) {            // one: fly that way
    uint8_t step = 2;
    if (run < 3) {              // the first moments are slower, for
      run++;                    // fine aiming and uneven thumbs
      step = 1;
    }
    if (held == LEFT) {
      if (shipX > 1) shipX -= step;
    } else if (shipX < 118) {
      shipX += step;
    }
  } else {
    run = 0;
  }

  for (uint8_t i = 0; i < SHOTS; i++) {
    if (shotY[i]) {
      if (shotY[i] > 12) shotY[i] -= 4;
      else shotY[i] = 0;
    }
  }

  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulY[i] == 0) continue;
    bulY[i] += 1 + (ticks & 1);
    if ((ticks & 1) == 0) bulX[i] += bulDX[i];
    if (bulY[i] > 63 || bulX[i] < 0 || bulX[i] > 127) {
      bulY[i] = 0;
      continue;
    }
    if (bulY[i] >= SHIP_Y && bulX[i] >= shipX && bulX[i] < shipX + 8) {
      bulY[i] = 0;
      hurt();
    }
  }

  if (giftY) {
    giftY++;
    if (giftY > 63) {
      giftY = 0;
    } else if (giftY > SHIP_Y - 7 && giftX + 7 > shipX && giftX < shipX + 8) {
      giftY = 0;
      sfx(100, -8, 10);
      if (giftKind == 1) twin = 1;
      else if (giftKind == 2) {
        if (pulses < 3) pulses++;
      } else if (lives < MAX_LIVES) lives++;
    }
  }
}

void enter(uint8_t i) {
  foeT[i] = 0;
  foeHome[i] = 8 + rnd() % 80;
  foeX[i] = foeHome[i];
  foeY[i] = 0;
}

void spawn(void) {
  if (spawnWait) {
    spawnWait--;
    return;
  }
  if (toSpawn == 0) return;
  for (uint8_t i = 0; i < FOES; i++) {
    if (foeType[i] == 0) {
      uint8_t kinds = level + 1;
      if (kinds > 5) kinds = 5;
      uint8_t t = 1 + rnd() % kinds;
      foeType[i] = t;
      foeHp[i] = 1;
      if (level > 5) foeHp[i] = 2;
      if (t == ROCK) foeHp[i] = 3;
      enter(i);
      toSpawn--;
      spawnWait = 34 - level * 2;
      return;
    }
  }
}

// moves every foe; returns how many are left
uint8_t moveFoes(void) {
  uint8_t left = 0;
  for (uint8_t i = 0; i < FOES; i++) {
    uint8_t t = foeType[i];
    if (t == 0) continue;
    left++;
    if (t == BOOM) {
      foeT[i]--;
      if (foeT[i] == 0) foeType[i] = 0;
      continue;
    }
    foeT[i]++;
    uint8_t p = foeT[i];
    if (t == MOTH) {
      foeX[i] = foeHome[i] + swing(p);
      foeY[i] = p >> 1;
    } else if (t == MANTA) {
      // flies in from beyond one edge and out past the other
      int16_t u = p;
      foeY[i] = 9 + u * (136 - u) / 143;
      u -= 8;
      if (i & 1) u = 120 - u;
      foeX[i] = u;
      if (p > 136) {
        enter(i);
        continue;
      }
    } else if (t == JELLY) {
      if (p > 250) {            // done looping: sinks off the bottom
        foeT[i] = 250;
        foeY[i]++;
      } else {
        foeX[i] = foeHome[i] + swing(p);
        foeY[i] = p;
        if (p > 9) {
          uint8_t w = swing(p - 10);
          foeY[i] = 10 + w - (w >> 2);
          foeY[i] += p >> 3;    // sinks a little on every loop
        }
      }
      if ((p & 63) == 40) enemyFire(foeX[i] + 4, foeY[i] + 8, 0);
    } else if (t == DART) {
      if (p < 45) {
        foeY[i] = p;            // slides in, then hovers
        if (p > 9) foeY[i] = 10 + ((p >> 2) & 1);
      } else {
        foeY[i] += 2;
        if (foeX[i] < shipX) foeX[i]++;
        if (foeX[i] > shipX) foeX[i]--;
      }
    } else {
      foeY[i] += 1;
      if (level > 6) foeY[i] += p & 1;
    }
    if (foeY[i] > 64) {         // got past: comes round again
      enter(i);
      continue;
    }
    if (t < ROCK && level > 1 && (p & 63) == 25 && (rnd() & 3) == 0) {
      enemyFire(foeX[i] + 4, foeY[i] + 8, 0);
    }
    if (foeY[i] + 7 > SHIP_Y && foeX[i] + 7 > shipX && foeX[i] < shipX + 7) {
      hurt();
      if (foeType[i] != BOOM) killFoe(i);
      continue;
    }
    for (uint8_t k = 0; k < SHOTS; k++) {
      if (shotY[k] && shotX[k] >= foeX[i] && shotX[k] < foeX[i] + 8 && shotY[k] >= foeY[i] && shotY[k] < foeY[i] + 9) {
        shotY[k] = 0;
        foeHp[i]--;
        if (foeHp[i] == 0) {
          killFoe(i);
          break;
        }
      }
    }
  }
  return left;
}

void moveBoss(uint8_t which) {
  if (bossHit) bossHit--;
  if (bossY < 8) {
    bossY++;
    return;
  }
  uint8_t t = ticks;
  if (which < 2) {
    int16_t to = 32 + swing(t) * 2;
    if (which) {
      to = swing(t >> 1) * 3;
      bossY = 8 + (swing(t) >> 2);
    }
    for (uint8_t n = 0; n < 2; n++) {   // glide there, never jump
      if (bossX < to) bossX++;
      if (bossX > to) bossX--;
    }
  } else {
    int16_t want = shipX - 12;  // the last one hunts you
    if (want < 0) want = 0;
    if (want > 95) want = 95;
    if (t & 1) {
      if (bossX < want) bossX++;
      if (bossX > want) bossX--;
    }
  }
  uint8_t gap = 31;
  if (which != 1) gap = 63;     // the hunter fires less often
  if ((t & gap) == 0) {
    sfx(140, -10, 4);
    enemyFire(bossX + 16, bossY + 32, 0);
    if (which) {
      enemyFire(bossX + 6, bossY + 30, -1);
      enemyFire(bossX + 26, bossY + 30, 1);
    }
  }
  for (uint8_t k = 0; k < SHOTS; k++) {
    if (shotY[k] && shotY[k] < bossY + 28 && shotX[k] >= bossX && shotX[k] < bossX + 32) {
      shotY[k] = 0;
      bossHit = 3;
      if (bossHp) bossHp--;
    }
  }
}

void drawGame(uint8_t boss) {
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      for (uint8_t i = 0; i < lives; i++) letter(i * 6, ';');
      for (uint8_t i = 0; i < pulses; i++) letter(34 + i * 6, '@');
      if (boss) {
        bar(56, 2, bossHp >> 1, 0x0F);
      } else {
        letter(62, 'S');
        number(0, 68, level + 1, 2);
      }
      number(0, 98, score, 5);
    } else {
      // falling stars, two speeds
      for (uint8_t i = 0; i < 12; i++) {
        uint8_t sy = i * 23 + (ticks >> 1);
        if (i & 1) sy = i * 23 + ticks;
        sy &= 63;
        if ((sy >> 3) == page) put((i * 53) & 127, 1 << (sy & 7));
      }
    }
    if (lives && !(safe & 2)) {
      sprite(shipX, SHIP_Y, shipArt, 8, 0);
      if (ticks & 2) bar(shipX + 3, SHIP_Y + 8, 2, 1);
    }
    for (uint8_t i = 0; i < FOES; i++) {
      uint8_t t = foeType[i];
      if (t && page) {         // keep the score line clear
        const uint8_t* s = foeArt + (t - 1) * 16;
        if (ticks & 8) s += 8;
        sprite(foeX[i], foeY[i], s, 8, 0);
      }
    }
    for (uint8_t i = 0; i < SHOTS; i++) {
      if (shotY[i]) bar(shotX[i], shotY[i], 1, 0x0F);
    }
    for (uint8_t i = 0; i < BULLETS; i++) {
      if (bulY[i]) bar(bulX[i] - 1, bulY[i], 2, 3);
    }
    if (giftY && (ticks & 4)) sprite(giftX, giftY, giftArt + giftKind * 8, 8, 0);
    if (boss && !(bossHit & 1)) bigPicture(bossX, bossY, bossArt + (boss - 1) * 16);
    if (flash && page && page == (flash >> 1) + 1) {
      for (uint8_t x = 0; x < 128; x++) buf[x] |= 0x3C;
    }
    sendStrip();
  }
  endFrame();
}

void sectorIntro(void) {
  playTune(startTune);
  for (uint8_t t = 0; t < 50; t++) {
    for (page = 0; page < 8; page++) {
      bigText(2, 28, PSTR("SECTOR"));
      number(5, 58, level + 1, 2);
      sendStrip();
    }
    endFrame();
  }
}

// returns 1 when the sector is clear, 0 when all lives are gone
uint8_t playSector(void) {
  clearField();
  bossHp = 0;
  flash = 0;
  safe = 30;
  run = 0;
  spawnWait = 10;
  toSpawn = 10 + level * 2;
  uint8_t left = 1;
  while (toSpawn || left) {
    moveShip();
    spawn();
    left = moveFoes();
    drawGame(0);
    if (lives == 0) return 0;
  }

  // guardians wait at the end of sectors 3, 6 and 10
  uint8_t boss = 0;
  if (level == 2) boss = 1;
  if (level == 5) boss = 2;
  if (level == 9) boss = 3;
  if (boss) {
    playTune(bossTune);
    bossHp = 20 + boss * 10;
    bossX = 48;
    bossY = -32;
    ticks = 16;
    while (bossHp) {
      moveShip();
      moveFoes();
      moveBoss(boss - 1);
      drawGame(boss);
      if (lives == 0) return 0;
    }
    clearField();
    score += 200 * boss;
    for (uint8_t t = 0; t < 45; t++) {
      bossHit = t;
      foeType[t & 3] = BOOM;
      foeX[t & 3] = bossX + (rnd() & 31) - 4;
      foeY[t & 3] = bossY + (rnd() & 31) - 4;
      if ((t & 7) == 0) sfx(80 + t, 14, 7);
      ticks++;
      drawGame(boss);
    }
    clearField();
  }
  score += 50;
  return 1;
}

void endScreen(uint8_t won) {
  if (score > high) {
    high = score;
    saveHigh(high);
  }
  if (won) playTune(winTune);
  else playTune(overTune);
  uint8_t t = 0;
  while (t < 40 || !pressed) {
    if (t < 255) t++;
    for (page = 0; page < 8; page++) {
      if (won) {
        bigText(0, 22, PSTR("WELL"));
        bigText(0, 76, PSTR("DONE"));
        text(3, 19, PSTR("THE NEBULA IS SAFE"));
      } else {
        bigText(0, 10, PSTR("GAME OVER"));
      }
      text(5, 25, PSTR("SCORE"));
      number(5, 73, score, 5);
      text(6, 25, PSTR("BEST"));
      number(6, 73, high, 5);
      sendStrip();
    }
    endFrame();
  }
}

void titleScreen(void) {
  while (1) {
    for (page = 0; page < 8; page++) {
      bigPicture(5, 0, iconArt);
      bigText(0, 46, PSTR("NEBULA"));
      bigText(2, 46, PSTR("PATROL"));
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
    lives = 4;
    pulses = 2;
    twin = 0;
    score = 0;
    kills = 0;
    shipX = 60;
    uint8_t alive = 1;
    while (alive && level < 10) {
      sectorIntro();
      alive = playSector();
      if (alive) level++;
    }
    endScreen(alive);
  }
}
