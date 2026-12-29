// ===================================================================
//  NOVA TROOPER  -  ARMOUR GRADE / NEBULA
//  Run-and-gun for the ATtiny85 "Cosmo" keychain console.
//  10 levels, 10 bosses.
//
//  LEFT  button: jump (tap again in the air for a double jump)
//  RIGHT button: shoot (hold for rapid fire)
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 16              // where the high score is saved
#include "nebula.h"

#define HERO_X 18
#define GROUND 640              // hero height on the ground, 1/16 pixels
#define MAX_LIVES 5
#define FOES 4
#define SHOTS 8
#define BULLETS 6

// foe types
#define WALKER  1
#define DRONE   2
#define TURRET  3
#define HOPPER  4
#define STAR    5
#define HEART   6
#define BOOM    7

uint8_t level;
uint8_t lives;
uint8_t power;                  // triple shot active
uint8_t safe;                   // frames of invulnerability left
uint8_t reload;
uint8_t jumps;
int16_t heroY;
int16_t heroV;
uint16_t score;
uint16_t high;
uint16_t dist;                  // how far the level has scrolled
uint16_t goal;                  // where the boss waits
uint8_t spawnWait;
uint8_t spawnCount;

int16_t foeX[FOES];
int16_t foeY[FOES];
uint8_t foeType[FOES];
uint8_t foeHp[FOES];

uint8_t shotX[SHOTS];           // 0 = free
uint8_t shotY[SHOTS];
int8_t shotV[SHOTS];

int16_t bulX[BULLETS];
int16_t bulY[BULLETS];
int8_t bulDX[BULLETS];          // 0 = free
int8_t bulDY[BULLETS];
uint8_t bulKind[BULLETS];       // 0 straight, 1 falls, 2 homing

uint8_t bossHp;
uint8_t bossHit;
uint8_t bossTime;
int16_t bossX;
int16_t bossY;

const uint8_t startTune[] PROGMEM = { 118, 3, 94, 3, 118, 3, 79, 7, 0 };
const uint8_t bossTune[] PROGMEM = { 158, 5, 200, 5, 158, 5, 200, 5, 126, 8, 0 };
const uint8_t clearTune[] PROGMEM = { 79, 3, 70, 3, 59, 3, 52, 3, 46, 10, 0 };
const uint8_t overTune[] PROGMEM = { 94, 6, 118, 6, 141, 6, 188, 16, 0 };
const uint8_t winTune[] PROGMEM = { 118, 4, 94, 4, 79, 4, 59, 8, 79, 4, 59, 4, 46, 18, 0 };

// for each boss: movement, weapon, frames between shots
// movement: 0 pace  1 hover  2 hop  3 lunge  4 jump between heights
// weapon: 0 low shot  1 lob  2 high+low  3 homing  4 aimed  5 all of them
const uint8_t bossInfo[] PROGMEM = {
  0, 0, 50,
  2, 0, 45,
  1, 4, 42,
  0, 1, 38,
  2, 1, 34,
  1, 3, 48,
  3, 0, 34,
  4, 2, 36,
  3, 3, 38,
  4, 5, 30
};

// 10 names, 11 characters each plus a zero
const char bossNames[] PROGMEM =
  "RUST BOT   \0" "MOON CRAB  \0" "EYE ORB    \0" "SPORE POD  \0"
  "ROCK GOLEM \0" "STAR SQUID \0" "SAW TANK   \0" "SKULL DRONE\0"
  "VOID WORM  \0" "NEBULA KING\0";

// is there a hole in the ground at this distance along the level?
uint8_t hole(uint16_t wx) {
  if (wx < 200 || wx >= goal) return 0;
  uint8_t t = wx >> 3;
  uint8_t width = 2;
  if (level > 4) width = 3;
  if ((t & 15) >= width) return 0;
  uint8_t k = ((t >> 4) + level) & 3;
  if (level < 3) return k == 1;
  return k != 0;
}

void hurt(void) {
  if (safe) return;
  if (lives) lives--;
  safe = 60;
  power = 0;
  sfx(60, 12, 10);
}

void enemyFire(int16_t x, int16_t y, int8_t dx, int8_t dy, uint8_t kind) {
  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulDX[i] == 0) {
      bulX[i] = x;
      bulY[i] = y;
      bulDX[i] = dx;
      bulDY[i] = dy;
      bulKind[i] = kind;
      return;
    }
  }
}

void shoot(int8_t v) {
  for (uint8_t i = 0; i < SHOTS; i++) {
    if (shotX[i] == 0) {
      shotX[i] = HERO_X + 9;
      shotY[i] = (heroY >> 4) + 7;
      shotV[i] = v;
      return;
    }
  }
}

void clearField(void) {
  for (uint8_t i = 0; i < FOES; i++) foeType[i] = 0;
  for (uint8_t i = 0; i < SHOTS; i++) shotX[i] = 0;
  for (uint8_t i = 0; i < BULLETS; i++) bulDX[i] = 0;
}

void moveHero(void) {
  if (safe) safe--;
  if (reload) reload--;

  if ((pressed & LEFT) && jumps < 2) {
    heroV = -72;
    if (jumps) heroV = -60;
    jumps++;
    sfx(90, -6, 5);
  }
  if (!(held & LEFT) && heroV < -24) heroV = -24;   // short tap, short hop

  heroV += 6;
  if (heroV > 90) heroV = 90;
  heroY += heroV;
  if (heroV >= 0 && heroY >= GROUND && heroY < GROUND + 112) {
    if (safe || !hole(dist + HERO_X + 4)) {
      heroY = GROUND;
      heroV = 0;
      jumps = 0;
    }
  }
  if (heroY > 1024) {           // fell in a hole
    safe = 0;
    hurt();
    heroY = 0;
    heroV = 0;
    jumps = 0;
  }

  if ((held & RIGHT) && reload == 0) {
    reload = 7;
    shoot(0);
    if (power) {
      shoot(1);
      shoot(-1);
    }
    if (sndTime == 0 && tune == 0) sfx(30, 9, 3);
  }
}

void spawn(void) {
  if (spawnWait) {
    spawnWait--;
    return;
  }
  spawnWait = 62 - level * 4 + (rnd() & 31);
  for (uint8_t i = 0; i < FOES; i++) {
    if (foeType[i] == 0) {
      uint8_t kinds = level + 1;
      if (kinds > 4) kinds = 4;
      uint8_t t = 1 + rnd() % kinds;
      spawnCount++;
      if ((spawnCount & 7) == 4) t = STAR;
      if ((spawnCount & 15) == 9) t = HEART;
      if (t == TURRET && hole(dist + 132)) t = DRONE;
      foeType[i] = t;
      foeX[i] = 128;
      foeHp[i] = 1;
      foeY[i] = 48;
      if (t == WALKER) foeY[i] = 40;
      if (t == TURRET) foeHp[i] = 3;
      return;
    }
  }
}

void moveFoes(uint8_t scroll) {
  int16_t hy = heroY >> 4;
  for (uint8_t i = 0; i < FOES; i++) {
    uint8_t t = foeType[i];
    if (t == 0) continue;
    foeX[i] -= scroll;
    uint8_t f = frame + i * 16;
    uint8_t tall = 8;
    if (t == WALKER) {
      tall = 16;
      foeX[i] -= f & 1;
      if (foeY[i] > 40 || hole(dist + foeX[i] + 4)) foeY[i] += 3;
    } else if (t == DRONE) {
      foeX[i]--;
      uint8_t p = f & 63;
      if (p > 31) p = 63 - p;
      foeY[i] = 14 + (p >> 1);
      if ((f & 63) == 20) enemyFire(foeX[i], foeY[i] + 6, -2, 1, 0);
    } else if (t == TURRET) {
      if ((f & 63) == 20 && foeX[i] > 50) enemyFire(foeX[i], 51, -3, 0, 0);
    } else if (t == HOPPER) {
      foeX[i]--;
      uint8_t p = f & 31;
      foeY[i] = 48 - p * (31 - p) / 10;
    } else if (t == BOOM) {
      foeHp[i]--;
      if (foeHp[i] == 0) foeType[i] = 0;
      continue;
    } else {
      foeY[i] = 32;             // star and heart float
    }
    if (foeX[i] < -8 || foeY[i] > 64) {
      foeType[i] = 0;
      continue;
    }
    // touching the hero?
    if (foeX[i] < HERO_X + 7 && foeX[i] > HERO_X - 7 && foeY[i] < hy + 15 && foeY[i] + tall > hy + 2) {
      if (t == STAR) {
        power = 1;
        foeType[i] = 0;
        sfx(100, -8, 10);
      } else if (t == HEART) {
        if (lives < MAX_LIVES) lives++;
        foeType[i] = 0;
        sfx(100, -8, 10);
      } else {
        hurt();
      }
      continue;
    }
    if (t > HOPPER) continue;   // pick-ups can't be shot
    for (uint8_t k = 0; k < SHOTS; k++) {
      if (shotX[k] && shotX[k] + 4 > foeX[i] && shotX[k] < foeX[i] + 8 && shotY[k] + 1 >= foeY[i] && shotY[k] < foeY[i] + tall) {
        shotX[k] = 0;
        foeHp[i]--;
        if (foeHp[i] == 0) {
          foeType[i] = BOOM;
          foeHp[i] = 7;
          if (t == WALKER) foeY[i] += 4;
          score += 10;
          sfx(120, 15, 6);
          break;
        }
      }
    }
  }
}

void moveShots(void) {
  for (uint8_t i = 0; i < SHOTS; i++) {
    if (shotX[i]) {
      shotX[i] += 5;
      shotY[i] += shotV[i];
      if (shotX[i] > 125 || shotY[i] < 8 || shotY[i] > 55) shotX[i] = 0;
    }
  }
}

void moveBullets(void) {
  int16_t hy = heroY >> 4;
  for (uint8_t i = 0; i < BULLETS; i++) {
    if (bulDX[i] == 0) continue;
    bulX[i] += bulDX[i];
    bulY[i] += bulDY[i];
    if (bulKind[i] == 1 && (frame & 3) == 0) bulDY[i]++;
    if (bulKind[i] == 2) {
      bulDY[i] = 0;
      if ((frame & 1) && bulX[i] > 48) {
        if (bulY[i] < hy + 7) bulDY[i] = 1;
        if (bulY[i] > hy + 7) bulDY[i] = -1;
      }
    }
    if (bulX[i] < -3 || bulY[i] > 54 || bulY[i] < 4) {
      bulDX[i] = 0;
      continue;
    }
    if (bulX[i] < HERO_X + 7 && bulX[i] + 2 > HERO_X && bulY[i] < hy + 15 && bulY[i] + 2 > hy + 1) {
      bulDX[i] = 0;
      hurt();
    }
  }
}

void moveBoss(void) {
  const uint8_t* info = bossInfo + level * 3;
  uint8_t move = pgm_read_byte(info);
  uint8_t gun = pgm_read_byte(info + 1);
  if (bossHit) bossHit--;
  if (bossX > 94) {             // walking in
    bossX--;
    return;
  }
  uint8_t p = frame & 63;
  uint8_t tri = p;
  if (tri > 31) tri = 63 - tri; // 0..31..0
  if (move == 0) {
    bossX = 94 - (tri >> 1);
  } else if (move == 1) {
    bossY = 8 + (tri >> 1);
  } else if (move == 2) {
    p = frame & 31;
    bossY = 24 - p * (31 - p) / 15;
  } else if (move == 3) {
    bossX = 94;
    if (frame & 64) bossX = 94 - tri - (tri >> 1);
  } else {
    if (p == 0) bossY = 8 + (rnd() & 1) * 16;
  }

  bossTime++;
  if (bossTime >= pgm_read_byte(info + 2)) {
    bossTime = 0;
    sfx(140, -10, 4);
    if (gun == 5) gun = rnd() % 5;
    if (gun == 0) {
      enemyFire(bossX, 47, -3, 0, 0);
    } else if (gun == 1) {
      enemyFire(bossX, bossY + 8, -2 - (rnd() & 1), -2, 1);
    } else if (gun == 2) {
      enemyFire(bossX, 49, -3, 0, 0);
      enemyFire(bossX, 14, -3, 0, 0);
    } else if (gun == 3) {
      enemyFire(bossX, bossY + 14, -2, 0, 2);
    } else {
      enemyFire(bossX, (heroY >> 4) + 8, -3, 0, 0);
    }
  }

  for (uint8_t k = 0; k < SHOTS; k++) {
    if (shotX[k] && shotX[k] > bossX && shotY[k] >= bossY && shotY[k] < bossY + 32) {
      shotX[k] = 0;
      bossHit = 3;
      if (bossHp) bossHp--;
    }
  }
}

void drawGame(uint8_t boss) {
  int16_t hy = heroY >> 4;
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      for (uint8_t i = 0; i < lives; i++) letter(i * 6, ';');
      if (boss) {
        bar(36, 2, bossHp, 0x0F);
      } else {
        letter(40, 'L');
        number(0, 46, level + 1, 2);
        if (power) letter(64, '@');
      }
      number(0, 98, score, 5);
    } else {
      // stars drift slower than the ground
      for (uint8_t i = 1; i < 7; i++) {
        if (page == i) put((i * 45 - (dist >> 2)) & 127, 1 << i);
      }
    }
    if (page == 7) {
      const uint8_t* g = groundArt + (level & 3) * 8;
      for (uint8_t x = 0; x < 128; x++) {
        if (!hole(dist + x)) buf[x] = pgm_read_byte(g + ((dist + x) & 7));
      }
    }

    if (lives && !(safe & 2)) {
      const uint8_t* s = heroArt;
      if (heroY != GROUND) s = heroArt + 32;
      else if (frame & 4) s = heroArt + 16;
      sprite(HERO_X, hy, s, 8, 1);
      bar(HERO_X + 7, hy + 7, 4, 3);
    }

    for (uint8_t i = 0; i < FOES; i++) {
      uint8_t t = foeType[i];
      if (t == WALKER) {
        const uint8_t* s = walkerArt;
        if (frame & 4) s = walkerArt + 16;
        sprite(foeX[i], foeY[i], s, 8, 1);
      } else if (t) {
        sprite(foeX[i], foeY[i], foeArt + (t - 2) * 8, 8, 0);
      }
    }
    for (uint8_t i = 0; i < SHOTS; i++) {
      if (shotX[i]) bar(shotX[i], shotY[i], 4, 1);
    }
    for (uint8_t i = 0; i < BULLETS; i++) {
      if (bulDX[i]) bar(bulX[i], bulY[i], 3, 7);
    }
    if (boss && !(bossHit & 1)) bigPicture(bossX, bossY, bossArt + level * 16);
    sendStrip();
  }
  endFrame();
}

void levelIntro(void) {
  playTune(startTune);
  for (uint8_t t = 0; t < 75; t++) {
    for (page = 0; page < 8; page++) {
      bigText(0, 16, PSTR("LEVEL"));
      if (page < 2) {
        // two big digits would cost more flash than they are worth
        number(0, 88, level + 1, 2);
      }
      bigPicture(4, 24, bossArt + level * 16);
      text(4, 44, PSTR("TARGET:"));
      text(6, 44, bossNames + level * 12);
      sendStrip();
    }
    endFrame();
  }
}

// returns 1 when the boss is beaten, 0 when all lives are gone
uint8_t playLevel(void) {
  clearField();
  dist = 0;
  goal = 700 + level * 50;
  heroY = GROUND;
  heroV = 0;
  jumps = 0;
  safe = 30;
  spawnWait = 20;
  while (dist < goal) {
    uint8_t scroll = 1;
    if (level > 5) scroll = 2;
    else if (level > 2) scroll = 1 + (frame & 1);
    dist += scroll;
    moveHero();
    spawn();
    moveFoes(scroll);
    moveShots();
    moveBullets();
    drawGame(0);
    if (lives == 0) return 0;
  }

  playTune(bossTune);
  bossHp = 16 + level * 5;
  bossX = 130;
  bossY = 24;
  bossTime = 0;
  while (bossHp) {
    moveHero();
    moveFoes(0);
    moveShots();
    moveBullets();
    moveBoss();
    drawGame(1);
    if (lives == 0) return 0;
  }

  // boss explodes
  clearField();
  score += 100 * (level + 1);
  for (uint8_t t = 0; t < 45; t++) {
    bossHit = t;
    foeType[t & 3] = BOOM;
    foeX[t & 3] = bossX + (rnd() & 31) - 4;
    foeY[t & 3] = bossY + (rnd() & 31) - 4;
    if ((t & 7) == 0) sfx(80 + t, 14, 7);
    safe = 0;
    moveHero();
    drawGame(1);
  }
  clearField();
  playTune(clearTune);
  for (uint8_t t = 0; t < 30; t++) {
    moveHero();
    moveShots();
    drawGame(0);
  }
  if (lives < MAX_LIVES) lives++;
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
        bigText(0, 22, PSTR("VICTORY"));
        text(3, 10, PSTR("THE GALAXY IS SAFE"));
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

// returns the level to start from
uint8_t titleScreen(void) {
  while (1) {
    for (page = 0; page < 8; page++) {
      bigPicture(3, 0, iconArt);
      bigText(0, 41, PSTR("NOVA"));
      bigText(2, 41, PSTR("TROOPER"));
      text(5, 34, PSTR("BEST"));
      number(5, 64, high, 5);
      if (level) {
        text(6, 0, PSTR("<CONTINUE AT LEVEL"));
        number(6, 114, level + 1, 2);
        text(7, 0, PSTR(">NEW GAME"));
      } else if (frame & 16) {
        text(7, 31, PSTR("PRESS START"));
      }
      sendStrip();
    }
    endFrame();
    seed += 77;                 // the wait makes each game different
    if (seed == 0) seed = 1;
    if (pressed & LEFT) return level;
    if (pressed & RIGHT) return 0;
  }
}

int main(void) {
  consoleInit();
  high = loadHigh();
  while (1) {
    level = titleScreen();
    lives = 4;
    power = 0;
    score = 0;
    spawnCount = 0;
    uint8_t alive = 1;
    while (alive && level < 10) {
      levelIntro();
      alive = playLevel();
      if (alive) level++;
    }
    endScreen(alive);
    if (alive) level = 0;
  }
}
