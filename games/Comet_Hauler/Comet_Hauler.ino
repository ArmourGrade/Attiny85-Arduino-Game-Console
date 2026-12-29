// ===================================================================
//  COMET HAULER  -  ARMOUR GRADE
//  Space shooter for the ATtiny85 "Cosmo" keychain console.
//  10 delivery routes, with a gatekeeper on every second one.
//  Cargo pods trail behind the ship. Each pod is an extra gun, takes
//  one hit for you, and pays a bonus if you deliver it.
//
//  LEFT  button: fly up        RIGHT button: fly down
//  BOTH  buttons: hold steady and shoot (hold for rapid fire)
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 96              // where the high score is saved
#include "nebula.h"

#define SHIP_X 34
#define FOES 6
#define SHOTS 8
#define BULLETS 6

#define KITE 1                  // glides up and down
#define SPINNER 2               // drifts towards your height
#define SPITTER 3               // shoots
#define ANVIL 4                 // slow, takes 4 hits
#define CHUNK 5                 // fast piece of comet, takes 2 hits
#define BOOM 6                  // explosion

uint8_t foeKind[FOES];
uint8_t foeX[FOES];             // screen position + 8, so 0 is off the left
uint8_t foeY[FOES];
uint8_t foeHp[FOES];
uint8_t foeT[FOES];
uint8_t shotX[SHOTS];           // 0 = free
uint8_t shotY[SHOTS];
uint8_t bulX[BULLETS];          // 0 = free
uint8_t bulY[BULLETS];
int8_t bulV[BULLETS];
uint8_t trail[32];              // where the ship was, for the pods
uint8_t trailAt;
uint8_t shipY;
uint8_t run;
uint8_t pods;                   // 0 to 3 in tow
uint8_t looseX;                 // drifting pod, screen position + 8
uint8_t looseY;
uint8_t looseT;
uint8_t reload;
uint8_t safe;
uint8_t spawnT;
uint8_t ticks;
uint16_t scroll;
uint8_t bossHp;
uint8_t bossX;
uint8_t bossY;
uint8_t bossDown;
uint8_t bossHit;
uint8_t bossT;
uint8_t lives;
uint8_t level;
uint16_t score;
uint16_t high;

const uint8_t levelTune[] PROGMEM = { 105, 3, 79, 3, 63, 3, 52, 3, 63, 6, 0 };
const uint8_t bossTune[] PROGMEM = { 188, 5, 178, 5, 188, 5, 141, 10, 0 };
const uint8_t doneTune[] PROGMEM = { 63, 4, 52, 4, 39, 4, 52, 4, 31, 12, 0 };
const uint8_t overTune[] PROGMEM = { 63, 6, 84, 6, 105, 6, 158, 16, 0 };

// comet surface below, from route 3, and above, from route 5
uint8_t floorAt(uint8_t x) {
  if (level < 2) return 0;
  uint8_t h = pgm_read_byte(surface + ((((scroll + x) >> 3) + level) & 31));
  if (level < 5) h >>= 1;
  return h;
}

uint8_t roofAt(uint8_t x) {
  if (level < 4) return 0;
  uint8_t h = pgm_read_byte(surface + ((((scroll + x) >> 3) + 11 + level * 3) & 31));
  if (level < 8) h >>= 1;
  return h;
}

uint8_t inRock(uint8_t x, uint8_t y) {
  return y < 8 + roofAt(x) || y > 63 - floorAt(x);
}

uint8_t gap(uint8_t a, uint8_t b) {
  if (a > b) return a - b;
  return b - a;
}

uint8_t podY(uint8_t n) {
  return trail[(trailAt - 6 - n * 6) & 31];
}

void hurt(void) {
  if (safe) return;
  if (pods) {
    pods--;                     // the last pod takes the hit
    safe = 45;
    sfx(110, 7, 12);
  } else {
    lives--;
    safe = 80;
    sfx(90, 7, 24);
  }
}

void fire(uint8_t x, uint8_t y) {
  for (uint8_t i = 0; i < SHOTS; i++) {
    if (shotX[i] == 0) {
      shotX[i] = x;
      shotY[i] = y;
      return;
    }
  }
}

void moveShip(void) {
  ticks++;
  scroll++;
  if (safe) safe--;
  if (reload) reload--;
  if (held == 3) {
    run = 0;
    if (reload == 0) {
      reload = 8;
      fire(SHIP_X + 8, shipY + 3);
      for (uint8_t i = 0; i < pods; i++) fire(SHIP_X - 2 - i * 10, podY(i) + 3);
      sfx(35, 7, 4);
    }
  } else if (held) {
    if (run < 4) run++;
    uint8_t v = 1;              // gentle at first, for small corrections
    if (run == 4) v = 2;
    if (held == LEFT) {
      if (shipY > 8 + v) shipY -= v;
      else shipY = 8;
    } else {
      shipY += v;
      if (shipY > 56) shipY = 56;
    }
  } else {
    run = 0;
  }
  trailAt = (trailAt + 1) & 31;
  trail[trailAt] = shipY;

  // the surface scrapes the ship and pushes it clear
  uint8_t r = 8 + roofAt(SHIP_X + 4);
  uint8_t f = 56 - floorAt(SHIP_X + 4);
  if (shipY + 1 < r) {
    shipY = r;
    hurt();
  }
  if (shipY > f + 1) {
    shipY = f;
    hurt();
  }

  // a drifting pod: fly into it to hook it on
  if (looseX) {
    looseX--;
    if (gap(looseX, SHIP_X + 8) < 9 && gap(looseY, shipY) < 9) {
      looseX = 0;
      if (pods < 3) pods++;
      else score += 20;
      score += 5;
      sfx(90, -7, 8);
    }
  } else {
    looseT--;
    if (looseT == 0) {
      looseX = 136;
      looseY = 24 + (rnd() & 15);
      looseT = 220;
    }
  }
}

void shootAt(uint8_t x, uint8_t y, int8_t v) {
  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulX[i] == 0) {
      bulX[i] = x;
      bulY[i] = y;
      bulV[i] = v;
      return;
    }
  }
}

// slope that sends a bullet roughly at the ship
int8_t aim(uint8_t y) {
  if (y > shipY + 12) return -1;
  if (y + 12 < shipY) return 1;
  return 0;
}

void addFoe(void) {
  if (spawnT) {
    spawnT--;
    return;
  }
  spawnT = 46 - level * 2;
  for (uint8_t i = 0; i < FOES; i++) {
    if (foeKind[i] == 0) {
      uint8_t top = level + 2;  // new kinds join route by route
      if (top > 5) top = 5;
      uint8_t k = 1 + rnd() % top;
      foeKind[i] = k;
      foeX[i] = 136;
      foeY[i] = 20 + (rnd() & 31);
      foeT[i] = rnd() & 63;
      foeHp[i] = 1;
      if (k == ANVIL) foeHp[i] = 4;
      if (k == CHUNK) foeHp[i] = 2;
      return;
    }
  }
}

void moveFoes(void) {
  for (uint8_t i = 0; i < FOES; i++) {
    uint8_t k = foeKind[i];
    if (k) {
      foeT[i]++;
      uint8_t v = 1;
      if (k == BOOM) {
        if (foeT[i] > 12) foeKind[i] = 0;
      } else {
        if (k == KITE) {
          if (level > 4) v = 1 + (ticks & 1);
          if (foeT[i] & 32) foeY[i]++;
          else foeY[i]--;
        }
        if (k == SPINNER) {
          v = 1 + (ticks & 1);
          if ((ticks & 3) == 0 && foeX[i] > SHIP_X + 20) {
            if (foeY[i] < shipY) foeY[i]++;
            if (foeY[i] > shipY) foeY[i]--;
          }
        }
        if (k == SPITTER && (foeT[i] & 63) == 40 && foeX[i] > 70) {
          shootAt(foeX[i] - 8, foeY[i] + 3, aim(foeY[i]));
        }
        if (k == ANVIL) v = ticks & 1;
        if (k == CHUNK) v = 2;
        if (gap(foeX[i], SHIP_X + 8) < 7 && gap(foeY[i], shipY) < 7) {
          hurt();
          foeKind[i] = BOOM;
          foeT[i] = 0;
        }
      }
      if (foeX[i] <= v) foeKind[i] = 0;
      else foeX[i] -= v;
    }
  }

  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulX[i]) {
      if (bulX[i] < 3) {
        bulX[i] = 0;
      } else {
        bulX[i] -= 2;
        if (ticks & 1) bulY[i] += bulV[i];
        if (inRock(bulX[i], bulY[i])) {
          bulX[i] = 0;
        } else if (bulX[i] > SHIP_X && bulX[i] < SHIP_X + 8 && bulY[i] > shipY && bulY[i] < shipY + 7) {
          bulX[i] = 0;
          hurt();
        }
      }
    }
  }

  for (uint8_t s = 0; s < SHOTS; s++) {
    if (shotX[s]) {
      shotX[s] += 5;
      uint8_t x = shotX[s];
      uint8_t y = shotY[s];
      if (x > 124 || inRock(x, y)) {
        shotX[s] = 0;
      } else if (bossHp && x + 4 > bossX && y >= bossY && y < bossY + 32) {
        shotX[s] = 0;
        bossHp--;
        bossHit = 4;
        score++;
        sfx(70, 9, 3);
      } else {
        for (uint8_t i = 0; i < FOES; i++) {
          uint8_t k = foeKind[i];
          uint8_t dy = y - foeY[i];
          if (shotX[s] && k && k < BOOM && dy < 8 && x + 12 > foeX[i] && x < foeX[i]) {
            shotX[s] = 0;
            foeHp[i]--;
            sfx(80, 12, 3);
            if (foeHp[i] == 0) {
              foeKind[i] = BOOM;
              foeT[i] = 0;
              score += k * 2;
              sfx(110, 10, 8);
            }
          }
        }
      }
    }
  }
}

// n: 0 to 4, each keeper has its own way of fighting
void moveBoss(uint8_t n) {
  if (bossHit) bossHit--;
  if (bossX > 94) {
    bossX--;
    return;
  }
  bossT++;
  uint8_t v = 1;
  if (n < 2) v = bossT & 1;
  if (bossDown) {
    bossY += v;
    if (bossY > 30) bossDown = 0;
  } else {
    bossY -= v;
    if (bossY < 10) bossDown = 1;
  }
  uint8_t mid = bossY + 15;
  uint8_t beat = bossT & 63;
  if (n == 0 && beat == 20) shootAt(94, mid, aim(mid));
  if (n == 1 && beat == 20) {
    shootAt(94, mid, 1);
    shootAt(94, mid, -1);
  }
  if (n == 2 && (beat == 10 || beat == 20 || beat == 30)) shootAt(94, mid, 0);
  if (n == 3 && beat == 16) {
    shootAt(94, mid, 0);
    shootAt(94, mid, 1);
    shootAt(94, mid, -1);
  }
  if (n == 4) {
    if (beat == 10 || beat == 42) {
      shootAt(94, bossY + 4, aim(bossY));
      shootAt(94, bossY + 28, aim(bossY + 28));
    }
    if (beat == 26) shootAt(94, mid, 0);
  }
}

void drawGame(void) {
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      for (uint8_t i = 0; i < lives; i++) letter(i * 6, ':');
      if (bossHp) {
        bar(40, 2, bossHp, 0x0F);
      } else {
        letter(44, 'R');
        number(0, 50, level + 1, 2);
      }
      number(0, 98, score, 5);
    } else {
      // stars drift past at two speeds
      for (uint8_t i = 0; i < 12; i++) {
        uint8_t y = i * 19 + 5;
        y &= 63;
        if ((y >> 3) == page) {
          uint8_t x = i * 37 - (scroll >> 1);
          if (i & 1) x = i * 37 - (scroll >> 2);
          buf[x & 127] |= 1 << (y & 7);
        }
      }
      if (level > 1) {
        for (uint8_t x = 0; x < 128; x++) {
          uint8_t top = page * 8;
          uint8_t f = 64 - floorAt(x);
          uint8_t r = 8 + roofAt(x);
          uint8_t v = 0;
          if (f < top + 8) {
            v = 0xFF;
            if (f > top) v <<= f - top;
          }
          if (r > top) {
            if (r >= top + 8) v = 0xFF;
            else v |= 0xFF >> (top + 8 - r);
          }
          // pits in the ice
          if (((x + scroll) & 7) == 3) v &= 0xBB;
          if (v) buf[x] = v;
        }
      }
      if (lives && !(safe & 2)) {
        sprite(SHIP_X, shipY, shipArt, 8, 0);
        if (ticks & 2) bar(SHIP_X - 2, shipY + 3, 2, 3);
      }
      for (uint8_t i = 0; i < pods; i++) sprite(SHIP_X - 10 - i * 10, podY(i), podArt, 8, 0);
      if (looseX) {
        sprite((int16_t)looseX - 8, looseY, podArt, 8, 0);
        if (ticks & 8) bar((int16_t)looseX - 6, looseY - 3, 3, 1);
      }
      for (uint8_t i = 0; i < FOES; i++) {
        uint8_t k = foeKind[i];
        if (k) {
          const uint8_t* s = foeArt + (k - 1) * 16;
          uint8_t t = ticks;
          if (k == BOOM) t = foeT[i] + 2;
          if (t & 8) s += 8;
          sprite((int16_t)foeX[i] - 8, foeY[i], s, 8, 0);
        }
      }
      for (uint8_t i = 0; i < SHOTS; i++) {
        if (shotX[i]) bar(shotX[i], shotY[i], 4, 1);
      }
      for (uint8_t i = 0; i < BULLETS; i++) {
        if (bulX[i]) bar(bulX[i], bulY[i], 2, 3);
      }
      if (bossHp && !(bossHit & 1)) bigPicture(bossX, bossY, bossArt + (level >> 1) * 16);
    }
    sendStrip();
  }
  endFrame();
}

void levelScreen(void) {
  playTune(levelTune);
  for (uint8_t t = 0; t < 60; t++) {
    for (page = 0; page < 8; page++) {
      bigText(1, 22, PSTR("ROUTE"));
      number(2, 88, level + 1, 2);
      if (level & 1) text(5, 16, PSTR("GATEKEEPER AHEAD"));
      else text(5, 22, PSTR("HAUL THE CARGO"));
      sendStrip();
    }
    endFrame();
  }
}

void clearField(void) {
  for (uint8_t i = 0; i < FOES; i++) foeKind[i] = 0;
  for (uint8_t i = 0; i < SHOTS; i++) shotX[i] = 0;
  for (uint8_t i = 0; i < BULLETS; i++) bulX[i] = 0;
}

// returns 1 when the cargo arrives, 0 when the last ship is lost
uint8_t playLevel(void) {
  levelScreen();
  clearField();
  shipY = 32;
  for (uint8_t i = 0; i < 32; i++) trail[i] = 32;
  pods = 1;
  looseX = 0;
  looseT = 100;
  safe = 60;
  spawnT = 30;
  scroll = 0;
  bossHp = 0;
  uint16_t goal = 1000 + level * 60;
  while (scroll < goal) {
    moveShip();
    if (scroll + 130 < goal) addFoe();
    moveFoes();
    drawGame();
    if (lives == 0) return 0;
  }

  if (level & 1) {
    playTune(bossTune);
    bossHp = 24 + level * 2;
    bossX = 128;
    bossY = 16;
    bossDown = 1;
    bossT = 0;
    while (bossHp) {
      moveShip();
      moveFoes();
      // a hit can finish the keeper before it moves
      if (bossHp) moveBoss(level >> 1);
      drawGame();
      if (lives == 0) return 0;
    }
    for (uint8_t i = 0; i < 4; i++) {
      foeKind[i] = BOOM;
      foeX[i] = bossX + 8 + (i & 1) * 16;
      foeY[i] = bossY + 4 + (i >> 1) * 14;
      foeT[i] = i * 2;
    }
    score += 50;
  }

  // cargo delivered: pay for the pods, a full load earns a ship
  playTune(doneTune);
  uint8_t paid = pods;
  score += paid * 25;
  if (paid == 3 && lives < 5) lives++;
  for (uint8_t i = 0; i < BULLETS; i++) bulX[i] = 0;
  for (uint8_t t = 0; t < 75; t++) {
    ticks++;
    moveFoes();
    for (page = 0; page < 8; page++) {
      text(2, 28, PSTR("CARGO SAFE @"));
      text(4, 34, PSTR("PODS"));
      number(4, 64, paid, 1);
      text(4, 76, PSTR("PAY"));
      number(4, 100, paid * 25, 2);
      if (paid == 3 && (t & 8)) text(6, 25, PSTR("BONUS SHIP :"));
      sendStrip();
    }
    endFrame();
  }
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
        text(3, 19, PSTR("ALL CARGO IS HOME"));
      } else {
        bigText(0, 10, PSTR("GAME OVER"));
        text(3, 25, PSTR("ROUTE"));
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
      bigText(0, 52, PSTR("COMET"));
      bigText(2, 52, PSTR("HAULER"));
      text(5, 34, PSTR("BEST"));
      number(5, 64, high, 5);
      if (level) {
        text(7, 1, PSTR("< ROUTE"));
        number(7, 46, level + 1, 2);
        text(7, 91, PSTR("NEW >"));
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
    lives = 3;
    uint8_t won = 0;
    while (!won && playLevel()) {
      if (level == 9) won = 1;
      else level++;
    }
    gameOver(won);
    if (won) level = 0;
  }
}
