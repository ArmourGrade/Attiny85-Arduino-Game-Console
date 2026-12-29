// ===================================================================
//  TINKER TREK  -  ARMOUR GRADE / NEBULA
//  Platform game for the ATtiny85 "Cosmo" keychain console.
//  Roll a one-wheeled robot through 10 scrapyard levels. Its charge
//  runs down all the time: grab batteries and land on top of the dock.
//
//  Hold LEFT or RIGHT:       roll that way
//  ...and tap the other one: jump (keep it down to jump higher)
//  Both together:            jump straight up
//  Tap jump again in the air: compressed-air boost (costs charge)
//
//  Board: ATtiny85, internal 8 MHz clock. No libraries needed.
// ===================================================================
#define EE_ADDR 64              // where the high score is saved
#include "nebula.h"

#define CHUNKS 14               // a level is 14 pieces of 8 x 7 tiles
#define LEVEL_W 896             // 14 * 64 pixels
#define DOCK_X 872              // the dock is solid, 16 x 16 pixels
#define DOCK_Y 40
#define MAX_LIVES 5
#define FULL 60
#define JET_COST 3              // charge used by one air boost

// things in the level
#define BATTERY 1
#define BUG     2               // bounce on it from above
#define BURR    3               // never touch
#define ZAPPER  4               // never touch, moves up and down
#define HEART   5
#define SPRING  6

uint8_t level;
uint8_t lives;
uint8_t charge;
uint8_t drain;
uint8_t safe;
uint8_t air;                    // frames since the wheel left the ground
uint8_t want;                   // a jump was asked for a moment ago
uint8_t sprung;
uint8_t boosted;                // the air boost is used up until landing
uint8_t jet;                    // frames of the air puff left to show
int16_t jetX;
int16_t jetY;
uint8_t go;                     // 0 stop, LEFT or RIGHT
uint8_t facing;
int16_t heroX;                  // 1/16 pixels
int16_t heroY;
int16_t heroVX;
int16_t heroVY;
uint8_t backChunk;              // restart point
int16_t backX;
int16_t backY;
uint16_t ticks;
uint16_t score;
uint16_t high;
uint8_t gone[6];                // 1 bit per thing already taken

int16_t thingX;                 // filled in by findThing()
int16_t thingY;

const uint8_t startTune[] PROGMEM = { 105, 3, 141, 3, 105, 3, 88, 3, 70, 7, 0 };
const uint8_t dockTune[] PROGMEM = { 105, 3, 83, 3, 70, 3, 52, 4, 62, 3, 52, 9, 0 };
const uint8_t overTune[] PROGMEM = { 88, 6, 94, 6, 105, 6, 118, 6, 211, 16, 0 };
const uint8_t winTune[] PROGMEM = { 105, 4, 88, 4, 70, 4, 52, 8, 62, 4, 52, 4, 41, 18, 0 };

uint8_t swing(uint8_t t) {      // 0..31..0 over 64 steps
  t &= 63;
  if (t > 31) t = 63 - t;
  return t;
}

uint8_t chunkAt(uint8_t c) {
  return pgm_read_byte(levels + level * CHUNKS + c);
}

// the 8 tiles of one level column, bit = screen strip
uint8_t tilesAt(uint8_t col) {
  if (col >= CHUNKS * 8) return 0;
  return pgm_read_byte(chunkTiles + chunkAt(col >> 3) * 8 + (col & 7));
}

uint8_t solid(int16_t x, int16_t y) {
  if (y < 8 || y > 63 || x < 0) return 0;
  if (y >= DOCK_Y && x >= DOCK_X && x < DOCK_X + 16) return 1;
  return (tilesAt(x >> 3) >> (y >> 3)) & 1;
}

uint8_t isGone(uint8_t id) {
  return (gone[id >> 3] >> (id & 7)) & 1;
}

void take(uint8_t id) {
  gone[id >> 3] |= 1 << (id & 7);
}

// kind of thing number k in piece c, and where it is right now
uint8_t findThing(uint8_t c, uint8_t k) {
  const uint8_t* p = chunkThings + chunkAt(c) * 6 + k * 2;
  uint8_t b = pgm_read_byte(p);
  uint8_t kind = b >> 3;
  if (kind == 0 || isGone(c * 3 + k)) return 0;
  if (kind == BATTERY) {        // fewer batteries from level 4 and level 7
    if (level > 2 && (c & 3) == 1) return 0;
    if (level > 5 && (c & 1)) return 0;
  }
  thingX = c * 64 + (b & 7) * 8;
  thingY = pgm_read_byte(p + 1);
  // bugs and zappers get faster, twice the speed by level 9
  uint8_t t = ((ticks * (4 + (level >> 1))) >> 3) + c * 16;
  if (kind == BUG) thingX += swing(t) - 16;
  if (kind == ZAPPER) thingY += swing(t + k * 32);
  return kind;
}

void toRestart(void) {
  heroX = backX;
  heroY = backY;
  heroVX = 0;
  heroVY = 0;
  go = 0;
  want = 0;
  air = 0;
}

void hurt(void) {
  if (lives) lives--;
  safe = 45;
  if (charge < 30) charge = 30;
  sfx(60, 12, 10);
  toRestart();
}

void moveHero(void) {
  ticks++;
  if (safe) safe--;
  if (want) want--;

  if (held == LEFT) go = LEFT;
  if (held == RIGHT) go = RIGHT;
  if (held == 0) go = 0;
  if (go) facing = go;
  if (pressed && held == (LEFT | RIGHT)) want = 5;

  int16_t target = 0;
  if (go == RIGHT) target = 28;
  if (go == LEFT) target = -28;
  if (heroVX < target) heroVX += 4;
  if (heroVX > target) heroVX -= 4;

  if (want && air < 4) {
    want = 0;
    air = 4;
    sprung = 0;
    heroVY = -72;
    sfx(100, -7, 5);
  }
  // in the air: fire the air jet once, unless the ground is so close
  // that the press was meant for the next jump
  if (jet) jet--;
  if (want && air >= 4 && !boosted && charge > JET_COST && heroVY > -52) {
    int16_t bx = heroX >> 4;
    int16_t by = (heroY >> 4) + 14;
    if (heroVY < 0 || (!solid(bx + 1, by) && !solid(bx + 6, by))) {
      want = 0;
      boosted = 1;
      sprung = 1;               // always gives the whole boost
      charge -= JET_COST;
      heroVY = -54;
      jet = 10;
      jetX = bx;
      jetY = by - 6;
      sfx(12, 5, 7);
    }
  }
  if (held != (LEFT | RIGHT) && !sprung && heroVY < -28) heroVY = -28;

  // sideways
  heroX += heroVX;
  if (heroX < 0) heroX = 0;
  if (heroX > (LEVEL_W - 8) * 16) heroX = (LEVEL_W - 8) * 16;
  int16_t px = heroX >> 4;
  int16_t py = heroY >> 4;
  if (heroVX > 0) {
    if (solid(px + 6, py + 1) || solid(px + 6, py + 7)) {
      px = ((px + 6) & ~7) - 7;
      heroX = px << 4;
      heroVX = 0;
    }
  } else if (heroVX < 0) {
    if (solid(px + 1, py + 1) || solid(px + 1, py + 7)) {
      px = ((px + 1) & ~7) + 7;
      heroX = px << 4;
      heroVX = 0;
    }
  }

  // up and down
  heroVY += 6;
  if (heroVY > 80) heroVY = 80;
  heroY += heroVY;
  py = heroY >> 4;
  if (air < 255) air++;
  if (heroVY >= 0) {
    if (solid(px + 1, py + 8) || solid(px + 6, py + 8)) {
      py = ((py + 8) & ~7) - 8;
      heroY = py << 4;
      heroVY = 0;
      air = 0;
      sprung = 0;
      boosted = 0;
      uint8_t c = px >> 6;
      if (c > backChunk) {      // each new piece is a restart point
        backChunk = c;
        backX = heroX;
        backY = heroY;
      }
    }
  } else if (solid(px + 1, py) || solid(px + 6, py)) {
    py = (py & ~7) + 8;
    heroY = py << 4;
    heroVY = 0;
  }
  if (py > 70) hurt();

  drain++;
  if (drain > 17 - level) {     // drains faster on every level
    drain = 0;
    if (charge) charge--;
    if (charge == 0) hurt();
    else if (charge < 10) sfx(50, 0, 2);
  }
}

void touchThings(void) {
  int16_t px = heroX >> 4;
  int16_t py = heroY >> 4;
  uint8_t c = px >> 6;
  uint8_t last = c + 2;
  if (last > CHUNKS) last = CHUNKS;
  if (c) c--;
  while (c < last) {
    for (uint8_t k = 0; k < 3; k++) {
      uint8_t kind = findThing(c, k);
      if (kind == 0) continue;
      if (px + 6 <= thingX || px >= thingX + 6 || py + 7 <= thingY || py >= thingY + 6) continue;
      if (kind == BATTERY) {
        take(c * 3 + k);
        charge += 12;
        if (charge > FULL) charge = FULL;
        score += 10;
        sfx(70, -8, 4);
      } else if (kind == HEART) {
        take(c * 3 + k);
        if (lives < MAX_LIVES) lives++;
        score += 50;
        sfx(100, -8, 10);
      } else if (kind == SPRING) {
        if (heroVY >= 0) {
          heroVY = -94;
          sprung = 1;
          boosted = 0;
          air = 4;
          sfx(150, -14, 8);
        }
      } else if (kind == BUG && heroVY > 0 && py + 1 < thingY) {
        take(c * 3 + k);
        heroVY = -50;
        sprung = 1;
        boosted = 0;
        score += 20;
        sfx(120, 15, 6);
      } else if (safe == 0) {
        hurt();
        return;
      }
    }
    c++;
  }
}

void drawGame(void) {
  int16_t px = heroX >> 4;
  int16_t py = heroY >> 4;
  int16_t cam = px - 50;
  if (cam < 0) cam = 0;
  if (cam > LEVEL_W - 128) cam = LEVEL_W - 128;
  for (page = 0; page < 8; page++) {
    if (page == 0) {
      for (uint8_t i = 0; i < lives; i++) letter(i * 6, ';');
      bar(34, 1, 1, 0x3F);      // battery gauge
      bar(35 + charge / 2, 2, 1, 0x0F);
      bar(35, 2, charge / 2, 0x0F);
      bar(65, 1, 1, 0x3F);
      letter(78, 'L');
      number(0, 84, level + 1, 2);
      number(0, 98, score, 5);
    } else {
      const uint8_t* art = tileArt + (level & 3) * 16;
      uint8_t mask = 1 << page;
      for (uint8_t x = 0; x < 128; x++) {
        uint16_t wx = cam + x;
        uint8_t t = tilesAt(wx >> 3);
        uint8_t sub = wx & 7;
        const uint8_t* a = 0;
        if (t & mask) {
          a = art;
          if (t & (mask >> 1)) a = art + 8;   // covered by another tile
        }
        // draw the rest of this tile without looking it up again
        while (sub < 8 && x < 128) {
          if (a) buf[x] = pgm_read_byte(a + sub);
          sub++;
          x++;
        }
        x--;
      }
      uint8_t first = cam >> 6;
      for (uint8_t c = first; c < first + 3 && c < CHUNKS; c++) {
        for (uint8_t k = 0; k < 3; k++) {
          uint8_t kind = findThing(c, k);
          if (kind) {
            const uint8_t* s = thingArt + (kind - 1) * 16;
            if (ticks & 8) s += 8;
            sprite(thingX - cam, thingY, s, 8, 0);
          }
        }
      }
      sprite(DOCK_X - cam, DOCK_Y, dockArt, 16, 1);
      // a bouncing arrow shows where to land
      if (px < DOCK_X - 6) sprite(DOCK_X + 4 - cam, 22 + ((ticks >> 3) & 3), arrowArt, 8, 0);
      if (jet) {                // the puff opens up and drifts down
        const uint8_t* s = jetArt;
        if (jet < 7) s += 8;
        if (jet < 4) s += 8;
        sprite(jetX - cam, jetY + (10 - jet) / 2, s, 8, 0);
      }
      if (lives && !(safe & 2)) {
        const uint8_t* s = heroArt;
        if (facing == LEFT) s += 16;
        if ((px >> 2) & 1) s += 8;
        sprite(px - cam, py, s, 8, 0);
      }
    }
    sendStrip();
  }
  endFrame();
}

void levelIntro(void) {
  playTune(startTune);
  for (uint8_t t = 0; t < 50; t++) {
    for (page = 0; page < 8; page++) {
      bigText(2, 34, PSTR("LEVEL"));
      number(5, 58, level + 1, 2);
      sendStrip();
    }
    endFrame();
  }
}

// standing on top of the dock?
uint8_t docked(void) {
  int16_t px = heroX >> 4;
  return air == 0 && heroY == (DOCK_Y - 8) * 16 && px > DOCK_X - 7 && px < DOCK_X + 15;
}

// returns 1 at the dock, 0 when all lives are gone
uint8_t playLevel(void) {
  for (uint8_t i = 0; i < 6; i++) gone[i] = 0;
  ticks = 0;
  charge = FULL;
  drain = 0;
  safe = 0;
  facing = RIGHT;
  sprung = 0;
  boosted = 0;
  jet = 0;
  backChunk = 0;
  backX = 128;
  backY = 768;
  toRestart();
  while (!docked()) {
    moveHero();
    touchThings();
    drawGame();
    if (lives == 0) return 0;
  }
  playTune(dockTune);
  while (charge) {              // left-over charge becomes points
    charge--;
    score += 2;
    drawGame();
  }
  for (uint8_t t = 0; t < 15; t++) drawGame();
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
        bigText(0, 16, PSTR("ALL HOME"));
        text(3, 25, PSTR("FULLY CHARGED"));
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
      bigPicture(6, 0, iconArt);
      bigText(0, 48, PSTR("TINKER"));
      bigText(2, 48, PSTR("TREK"));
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
    score = 0;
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
