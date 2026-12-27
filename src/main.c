#include <eadk.h>

const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Bowling";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 0;

#define LANE 0xDD0F
#define GUTTER 0x4208
#define F 16 /* virgule fixe */

typedef struct { int x, y, vx, vy, up, fly; } Pin;
static Pin pin[10];
static int rolls[21], nr, lvl = 1;
typedef struct { int x, v, y; eadk_rect_t box; } Bar;
static Bar bar[2];
static int nbar;
static int skin, best[5], last_total;
#define NSK 24
/* motif, couleur principale, 2e, 3e */
static const struct { const char *name; uint8_t type; eadk_color_t a, b, c; } sk[NSK] = {
  {"Ocean   ",0,0x001F,0,0}, {"Rubis   ",0,0xD000,0,0}, {"Jade    ",0,0x0560,0,0},
  {"Or      ",10,0xE5C0,0xFF2C,0}, {"Violet  ",0,0x981B,0,0}, {"Nuit    ",0,0x2945,0,0},
  {"Camo    ",1,0x4B45,0x8C4A,0x2943}, {"Desert  ",1,0xD590,0xAB89,0x72A6},
  {"Arctique",1,0xE75D,0x9CF3,0x52AA}, {"C.Rose  ",1,0xF81F,0xFD19,0x8010},
  {"C.Marine",1,0x0233,0x04BB,0x0109}, {"Tigre   ",9,0xFC60,0x1000,0},
  {"Zebre   ",9,0xFFFF,0x0000,0}, {"Rayures ",2,0xF800,0xFFFF,0},
  {"Abeille ",2,0xFFE0,0x0000,0}, {"Damier  ",3,0xFFFF,0x0000,0},
  {"Pois    ",4,0xF800,0xFFFF,0}, {"Spirale ",5,0x07FF,0x001F,0},
  {"France  ",6,0x0015,0xFFFF,0xE800}, {"Soleil  ",6,0xF800,0xFD20,0xFFE0},
  {"Galaxie ",8,0x2010,0x780F,0xFFFF}, {"Lave    ",10,0x2000,0xF800,0},
  {"Marbre  ",10,0xDEFB,0x6B6D,0}, {"Neon    ",3,0xF81F,0x07FF,0}};

static int hash(int x, int y) { return ((x*73 ^ y*151 ^ x*y*37) >> 2) & 255; }
static int tri(int v) { v &= 31; return v < 16 ? v : 31 - v; }
static int pw = -1, bvx, bvy; /* force et vitesse du lancer */
static struct { int x, y, t, p; } spk[6];
static int nspk;

#define CX 210
#define BH 24 /* hauteur d'une bande */
#define NAVY 0x08A8

static eadk_color_t buf[220*BH];
static int y0, gauge = -1;

/* Dessine dans la bande en memoire : rien ne clignote */
static void rect(int x, int y, int w, int h, eadk_color_t c) {
  int x1 = x + w > 320 ? 320 : x + w, y1 = y + h > y0 + BH ? y0 + BH : y + h;
  if (x < 100) x = 100;
  if (y < y0) y = y0;
  for (int j = y; j < y1; j++)
    for (int i = x; i < x1; i++) buf[(j - y0)*220 + i - 100] = c;
}

static void text(const char *s, int x, int y) {
  eadk_display_draw_string(s, (eadk_point_t){x, y}, false, eadk_color_white, NAVY);
}

static void fill(int x, int y, int w, int h, eadk_color_t c) {
  eadk_display_push_rect_uniform((eadk_rect_t){x, y, w, h}, c);
}

static void label(const char *s, int x, int y, eadk_color_t fg, eadk_color_t bg) {
  eadk_display_draw_string(s, (eadk_point_t){x, y}, false, fg, bg);
}

/* Message en bas du panneau (14 caracteres) */
static void msg(int line, const char *s) {
  char t[] = "              ";
  for (int i = 0; i < 14 && s[i]; i++) t[i] = s[i];
  text(t, 1, 206 + line*16);
}

static bool down(eadk_key_t key) {
  return eadk_keyboard_key_down(eadk_keyboard_scan(), key);
}

static void disc(int x, int y, int r, eadk_color_t c) {
  if (y + r < y0 || y - r >= y0 + BH) return;
  for (int j = -r; j <= r; j++) {
    int i = 0;
    while ((i+1)*(i+1) + j*j <= r*r) i++;
    rect(x - i, y + j, 2*i + 1, 1, c);
  }
}

static int scale(int wy) { return 256*90 / ((222*F - wy)/F + 90); }
static int px(int wx, int s) { return CX + (wx - 160*F)*s*2 / (256*F); }
static int py(int s) { return 10 + 210*s/256; }

static int tick, spin_a; /* images ; angle de la boule (0..15) */

/* Ellipse pour les ombres */
static void oval(int x, int y, int rx, int ry, eadk_color_t c) {
  if (y + ry < y0 || y - ry >= y0 + BH) return;
  for (int j = -ry; j <= ry; j++) {
    int i = 0;
    while ((i+1)*(i+1)*ry*ry + j*j*rx*rx <= rx*rx*ry*ry) i++;
    rect(x - i, y + j, 2*i + 1, 1, c);
  }
}

static void background(void) {
  /* mur, neons et lampes */
  rect(100, 0, 220, 30, 0x1970);
  rect(100, 30, 220, 38, 0x3A18);
  for (int j = 36; j < 66; j += 8) { /* briques */
    rect(100, j, 220, 1, 0x2990);
    for (int i = 100 + (j & 8); i < 320; i += 16) rect(i, j, 1, 8, 0x2990);
  }
  for (int i = 0; i < 14; i++) /* fanions */
    for (int j = 0; j < 6; j++)
      rect(102 + i*16 + j, 22 + j, 11 - 2*j, 1, i % 3 == 0 ? 0xF800 : i % 3 == 1 ? 0xFFE0 : 0x07FF);
  for (int x = 112; x < 320; x += 39)
    for (int j = 16; j < 28; j += 2) rect(x - (j - 12)/2, j, j - 11, 1, 0x6B9D);
  rect(100, 28, 220, 3, 0xF81F);
  for (int x = 112; x < 320; x += 39) {
    disc(x, 12, 5, 0xFFF4);
    rect(x + 14, 33, 6, 35, 0x2B16);
    rect(x + 15, 33, 2, 35, 0x5CDB);
    rect(x - 2, 0, 5, 7, 0x8410);
    disc(x, 12, 3, eadk_color_white);
    rect(x + 27, 42, 3, 3, 0xFFE0); /* etoiles */
    rect(x + 28, 40, 1, 7, 0xFFE0);
  }
  rect(CX - 36, 46, 72, 22, 0x2104);
  rect(CX - 36, 46, 72, 4, 0x07FF);
  rect(CX - 36, 50, 3, 18, 0x07FF);
  rect(CX + 33, 50, 3, 18, 0x07FF);
  rect(100, 66, 220, 2, 0x07FF);
  for (int j = y0 < 68 ? 68 : y0; j < y0 + BH; j++) {
    int k = (j - 10)*256/210;
    int g = 60*2*k/256, l = 48*2*k/256;
    rect(100, j, 220, 1, (k*5/64) & 1 ? 0x5011 : 0x600F); /* moquette */
    rect(CX - g - 3, j, 2*g + 6, 1, 0xC618); /* rails */
    rect(CX - g, j, 2*g, 1, GUTTER);
    rect(CX - (g + l)/2 - 1, j, 2, 1, 0x2104);
    rect(CX + (g + l)/2 - 1, j, 2, 1, 0x2104);
    rect(CX - l, j, 2*l, 1, j == 190 || j == 191 ? 0x9000 : j < 112 ? 0xE5B2 : LANE);
    rect(CX - l/2, j, l/6, 1, j < 112 ? 0xF657 : 0xEDD3); /* reflet */
    if ((j > 72 && j < 86) || (j > 140 && j < 150)) /* halos */
      rect(CX - l/4, j, l/2, 1, j < 112 ? 0xFF19 : 0xEE35);
    rect(CX - l, j, 3, 1, 0xAC0A); /* bords ombres */
    rect(CX + l - 3, j, 3, 1, 0xAC0A);
    if (j % 14 < 3) { /* ampoules clignotantes et motifs */
      eadk_color_t c = (j/14) % 2 ? 0xFFE0 : 0xF81F;
      rect(CX - g - 9, j, 3, 1, c);
      rect(CX + g + 6, j, 3, 1, c);
      rect(104 + j % 7, j, 3, 1, 0x07FF);
      rect(312 - j % 7, j, 3, 1, 0x07FF);
    }
    for (int m = -2; m <= 2; m++) { /* lattes et fleches */
      bool arrow = j >= 112 && j < 119 + (m ? 0 : 5);
      int e = arrow ? (j - 112)/2 : 0;
      rect(CX + m*32*k/256 - e, j, 2*e + 1, 1, arrow ? 0x9000 : 0xBC0A);
    }
  }
}

static void drawPin(const Pin *p) {
  int s = scale(p->y), r = 14*s/256, x = px(p->x, s);
  int y = py(s) - p->fly*(24 - p->fly)*s/(8*256);
  if (r < 3) r = 3;
  oval(px(p->x, s) + r, py(s), r*2, r/2 + 1, 0x9347);
  disc(x, y - r, r + 1, 0x4208);
  rect(x - r/2 - 1, y - 4*r, 2*(r/2) + 3, 3*r, 0x4208);
  disc(x, y - 4*r, r*2/3 + 1, 0x4208);
  disc(x, y - r, r, eadk_color_white);
  rect(x - r/2, y - 4*r, 2*(r/2) + 1, 3*r, eadk_color_white);
  disc(x, y - 4*r, r*2/3, eadk_color_white);
  rect(x + r/2, y - r - r/2, r/3 + 1, r, 0xBDF7);
  rect(x - r/2, y - 3*r, 2*(r/2) + 1, 2, 0xF800);
}

/* Poussiere et flammes derriere la boule */
static void trail(int x, int y) {
  int n = 2 + pw/12;
  bool fire = pw >= 92;
  for (int k = n; k > 0; k--) {
    int wx = x - bvx*k, wy = y - bvy*k*3/2;
    if (wy > 232*F) continue;
    int s = scale(wy), r = 16*s/256, j = k*7 % 7 - 3 + (k % 2)*4 - 2;
    int cx = px(wx, s) + j, cy = py(s) - r;
    int t = r*(n + 1 - k)/(n + 1) + 1;
    if (fire) { /* flammes */
      disc(cx, cy - k % 3, t + 2, 0xF800);
      disc(cx - j, cy, t, 0xFD20);
      disc(cx, cy + 1, t/2, 0xFFE0);
    } else { /* poussiere */
      disc(cx - j*2, py(s) - 3 - k % 3, t/3 + 1, k % 2 ? 0xF79E : 0xCE59);
      rect(cx + j*4, py(s) - 6 - (k*3) % 8, 2, 2, 0xFFFF);
    }
  }
}

static void sparks(void) {
  for (int i = 0; i < 6; i++) {
    if (!spk[i].t) continue;
    int s = scale(spk[i].y), a = 9 - spk[i].t; /* les eclats s'ecartent */
    int cx = px(spk[i].x, s), cy = py(s) - 10*s/128;
    static const int8_t d[8][2] = {{3,0},{2,2},{0,3},{-2,2},{-3,0},{-2,-2},{0,-3},{2,-2}};
    int q = spk[i].p, step = q > 60 ? 1 : 2; /* 4 ou 8 rayons */
    for (int k = 0; k < 8; k += step)
      for (int m = 0; m < 3; m++)
        rect(cx + d[k][0]*(a + m)*(30 + q)/130, cy + d[k][1]*(a + m)*(30 + q)/130, 2 + q/70, 2 + q/70,
             m == 2 ? 0xFFFF : k % 2 ? 0xFFE0 : 0xFD20);
    if (a < 3) disc(cx, cy, (6 - a*2)*(30 + q)/80 + 1, 0xFFFF);
  }
}

/* Sphere texturee et ombree ; roll fait defiler le motif */
static void body(int cx, int cy, int r, int roll) {
  int type = sk[skin].type;
  for (int j = -r; j <= r; j++) {
    if (cy + j < y0 || cy + j >= y0 + BH) continue;
    for (int i = -r; i <= r; i++) {
      int d = (i*i + j*j)*16/(r*r + 1);
      if (i*i + j*j > r*r) continue;
      int u = i*32/r + 64, v = j*32/r + 64 + roll*4;
      eadk_color_t c = sk[skin].a, c2 = sk[skin].b, c3 = sk[skin].c;
      if (type == 1) { /* camouflage */
        int h = hash((u + tri(v*2)/2)/13, (v + tri(u*3)/2)/11) % 3;
        if (h) c = h == 1 ? c2 : c3;
      } else if (type == 2) { if ((v/8) & 1) c = c2; }
      else if (type == 3) { if (((u/11) + (v/11)) & 1) c = c2; }
      else if (type == 4) { if ((tri(u*2) - 8)*(tri(u*2) - 8) + (tri(v*2) - 8)*(tri(v*2) - 8) < 20) c = c2; }
      else if (type == 5) { if (((u + v + tri(d*4))/9) & 1) c = c2; }
      else if (type == 6) c = u < 54 ? c : u < 75 ? c2 : c3;
      else if (type == 8) { if (tri(u + v/2) > 9) c = c2; if (hash(u/3, v/3) > 246) c = c3; }
      else if (type == 9) { if (((v + tri(u*2))/6) % 3 == 0) c = c2; }
      else if (type == 10) { if (tri(u + tri(v*3) + hash(u/9, v/9)/32) < 3) c = c2; }
      if (d >= 12) c = (c >> 1) & 0x7BEF; /* bord dans l'ombre */
      else if ((i + r/3)*(i + r/3) + (j + r/3)*(j + r/3) < r*r/7)
        c = ((c >> 1) & 0x7BEF) + 0x7BEF; /* reflet */
      rect(cx + i, cy + j, 1, 1, c);
    }
  }
}

static void drawBall(int x, int y) {
  if (pw >= 0) trail(x, y);
  static const int8_t sn[16] = {0,24,45,59,64,59,45,24,0,-24,-45,-59,-64,-59,-45,-24};
  int s = scale(y), r = 16*s/256, cx = px(x, s), cy = py(s) - r;
  oval(cx + r/3, cy + r, r + 2, r/3 + 1, 0x8A85);
  body(cx, cy, r, spin_a);
  for (int k = 0; k < 3; k++) { /* trous et marques sur la sphere */
    int a = (spin_a + k*2) & 15, b = (a + 8) & 15;
    int z = sn[(a + 4) & 15];
    if (z > 0) disc(cx + (k - 1)*r/4, cy - sn[a]*r*3/256, r/8 + (z > 40), eadk_color_black);
    if (sn[(b + 4) & 15] > 0) disc(cx + (1 - k)*r/3, cy - sn[b]*r*3/256, r/10, 0xC618);
  }
  disc(cx - r/2, cy - r/2, r/7, eadk_color_white);
}

static void drawBar(const Bar *p) {
  int s = scale(p->y), l = px(p->x - 16*F, s), w = px(p->x + 16*F, s) - l;
  int h = 30*s/256, y = py(s) - h;
  oval(l + w/2, y + h, w/2 + 3, 4, 0x8A85);
  rect(l, y, w, h, 0x2104);
  rect(l + 1, y + 1, w - 2, h/2 - 1, 0x4A69); /* reflet metal */
  rect(l, y - 2, w, 2, 0x07FF);              /* neon */
  rect(l, y + h - 2, w, 2, 0xF81F);
  for (int i = 5; i < w - 9; i += 9)         /* chevrons animes */
    for (int j = 3; j < h - 3; j++)
      rect(l + i + (j < h/2 ? j : h - j)/2 * (p->v > 0 ? 1 : -1), y + j, 3, 1,
           (i/9) % 3 ? 0xFD20 : 0xFFE0);
  for (int e = 0; e < 2; e++) {              /* poteaux et voyants */
    int x = e ? l + w - 2 : l - 3;
    rect(x, y - 5, 5, h + 5, 0xC618);
    rect(x + 1, y - 5, 1, h + 5, 0xFFFF);
    disc(x + 2, y - 6, 3, 0xF800);
  }
}

static void moveBars(void) {
  for (int i = 0; i < nbar; i++) {
    bar[i].x += bar[i].v;
    if (bar[i].x < 128*F || bar[i].x > 192*F) bar[i].v = -bar[i].v;
  }
}

static int fx, fxt; /* effet : 1 spare, 2 strike ; temps */

/* Grosses lettres 5x7 dessinees en memoire */
static void big(const char *w, int x, int y, eadk_color_t c) {
  static const char names[] = "STRIKEPA!BOWLNG";
  static const uint8_t font[15][7] = {
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {30,17,17,30,20,18,17},
    {31,4,4,4,4,4,31}, {17,18,20,24,20,18,17}, {31,16,16,30,16,16,31},
    {30,17,17,30,16,16,16}, {14,17,17,31,17,17,17}, {4,4,4,4,4,0,4},
    {30,17,17,30,17,17,30}, {14,17,17,17,17,17,14}, {17,17,17,21,21,21,10},
    {16,16,16,16,16,16,31}, {17,25,21,19,17,17,17}, {14,17,16,23,17,17,14}};
  for (; *w; w++, x += 30) {
    int n = 0;
    while (names[n] != *w) n++;
    for (int j = 0; j < 7; j++)
      for (int i = 0; i < 5; i++)
        if (font[n][j] & (16 >> i)) rect(x + i*5, y + j*5, 5, 5, c);
  }
}

static void effects(void) {
  static const eadk_color_t col[6] = {0xF800, 0xFFE0, 0x07E0, 0x07FF, 0xF81F, 0xFD20};
  for (int n = 0; n < (fx == 2 ? 90 : 0); n++) { /* confettis */
    int x = 100 + (n*73) % 220 + ((fxt + n*7) % 32 < 16 ? (fxt + n*7) % 16 : 15 - (fxt + n*7) % 16) - 8;
    int y = fxt*(3 + n % 4) - (n*47) % 160;
    int w = (fxt + n) % 8 < 4 ? 6 : 2; /* ils tournoient */
    rect(x, y, w, 8 - w, col[n % 6]);
  }
  const char *word = fx == 2 ? "STRIKE!" : "SPARE!";
  int x = fx == 2 ? 108 : 123;
  int y = fxt < 12 ? -40 + fxt*11 : 92; /* le mot tombe en place */
  rect(100, y - 10, 220, 55, 0x1008);
  eadk_color_t gold = fxt/6 % 2 ? 0xFEA0 : 0xFF2C;
  rect(100, y - 10, 220, 3, fx == 2 ? col[fxt/4 % 6] : gold);
  rect(100, y + 42, 220, 3, fx == 2 ? col[fxt/4 % 6] : gold);
  big(word, x + 3, y + 3, eadk_color_black);
  big(word, x, y, fx == 2 ? col[fxt/3 % 6] : gold);
}

/* Une image complete, bande par bande, a 40 images/s */
static void frame(bool ball, int x, int y) {
  static uint64_t last;
  while (eadk_timing_millis() - last < 25) eadk_timing_msleep(1);
  last = eadk_timing_millis();
  eadk_display_wait_for_vblank();
  tick++;
  for (y0 = 0; y0 < 240; y0 += BH) {
    background();
    bool b = ball;
    for (int i = 9; i >= 0; i--) {
      if (b && y < pin[i].y) { drawBall(x, y); b = false; }
      if (pin[i].up || pin[i].fly) drawPin(&pin[i]);
    }
    for (int i = 0; i < nbar; i++) {
      if (b && y < bar[i].y) { drawBall(x, y); b = false; }
      drawBar(&bar[i]);
    }
    if (b) drawBall(x, y);
    sparks();
    if (gauge >= 0) {
      rect(291, 64, 26, 112, eadk_color_white);
      rect(293, 66, 22, 108, 0x1008);
      for (int i = 0; i < 12; i++) {
        eadk_color_t c = i < 5 ? 0x07E0 : i < 8 ? 0xFFE0 : i < 10 ? 0xFD20 : 0xF800;
        bool on = gauge*12 > i*100;
        rect(296, 164 - i*8, 16, 6, on ? c : 0x3186);
        if (on) rect(297, 165 - i*8, 14, 1, eadk_color_white);
      }
      int y = 170 - gauge*96/100; /* curseur */
      for (int i = 0; i < 6; i++) rect(283 + i, y - 5 + i, 1, 11 - 2*i, eadk_color_white);
    }
    if (fx) effects();
    eadk_display_push_rect((eadk_rect_t){100, y0, 220, BH}, buf);
  }
  for (int i = 0; i < 6; i++) if (spk[i].t) spk[i].t--;
}

static void setup(void) {
  int n = 0;
  for (int r = 0; r < 4; r++)
    for (int i = 0; i <= r; i++)
      pin[n++] = (Pin){(160 - 11*r + 22*i)*F, (70 - 17*r)*F, 0, 0, 1, 0};
}

static int isqrt(int n) {
  int r = 0;
  while ((r+1)*(r+1) <= n) r++;
  return r;
}

/* Si (x,y) touche la quille q, elle part dans l'axe du choc */
static bool hit(int x, int y, int speed, int reach, Pin *q) {
  int dx = q->x - x, dy = q->y - y, d2 = dx*dx + dy*dy;
  if (!q->up || d2 >= reach*reach*F*F) return false;
  int d = isqrt(d2) + 1;
  q->up = 0;
  q->fly = 24;
  q->vx = dx*speed/d + (int)(eadk_random() % 25) - 12;
  q->vy = dy*speed/d - speed/5;
  spk[nspk].x = (x + q->x)/2;
  spk[nspk].y = (y + q->y)/2;
  spk[nspk].t = 8;
  spk[nspk].p = pw < 0 ? 0 : pw;
  nspk = (nspk + 1) % 6;
  return true;
}

static void cell(int n, char *c) {
  *c = n == 10 ? 'X' : n == 0 ? '-' : '0' + n;
}

static void board(void) {
  int i = 0, total = 0;
  fill(0, 0, 100, 206, NAVY);
  fill(0, 0, 100, 20, 0xF81F);
  char title[] = "NIVEAU 1";
  title[7] = '0' + lvl;
  label(title, 22, 3, eadk_color_white, 0xF81F);
  for (int f = 0; f < 10; f++) { /* grille */
    int y = 22 + f*18;
    char num[] = "10";
    if (f < 9) { num[0] = '1' + f; num[1] = 0; }
    fill(1, y, 18, 16, 0x07FF);
    label(num, f < 9 ? 6 : 3, y + 1, NAVY, 0x07FF);
    for (int k = 0; k < (f == 9 ? 3 : 2); k++) fill(21 + k*14, y, 13, 16, 0x2150);
    fill(65, y, 34, 16, eadk_color_white);
  }
  for (int f = 0; f < 10 && i < nr; f++) {
    char s[] = "              ";
    int a = rolls[i], b = i+1 < nr ? rolls[i+1] : -1, c = i+2 < nr ? rolls[i+2] : -1;
    int used = (a == 10 && f < 9) ? 1 : 2;
    bool done;
    if (f == 9) done = b >= 0 && (a + b < 10 || c >= 0);
    else if (a == 10) done = c >= 0;
    else done = b >= 0 && (a + b < 10 || c >= 0);
    s[0] = f == 9 ? '1' : ' ';
    s[1] = f == 9 ? '0' : '1' + f;
    cell(a, &s[3]);
    if (b >= 0 && used + (f == 9) > 1) {
      cell(b, &s[4]);
      if (a < 10 && a + b == 10) s[4] = '/';
    }
    if (f == 9 && c >= 0) {
      cell(c, &s[5]);
      if (a == 10 && b < 10 && b + c == 10) s[5] = '/';
    }
    if (done) {
      total += a + (b > 0 ? b : 0) + ((a == 10 || a + b == 10) ? c : 0);
      s[9] = total >= 100 ? '0' + total/100 : ' ';
      s[10] = total >= 10 ? '0' + total/10%10 : ' ';
      s[11] = '0' + total%10;
    }
    int y = 22 + f*18;
    for (int k = 0; k < 3; k++) {
      char m[] = {s[3 + k], 0};
      if (m[0] == ' ') continue;
      eadk_color_t bg = m[0] == 'X' ? 0xF800 : m[0] == '/' ? 0x05E0 : 0x2150;
      fill(21 + k*14, y, 13, 16, bg);
      label(m, 24 + k*14, y + 1, eadk_color_white, bg);
    }
    s[12] = 0;
    if (done) label(&s[9], 71, y + 1, eadk_color_black, eadk_color_white);
    i += used;
    last_total = total;
  }
}

/* Un lancer : renvoie le nombre de quilles tombees, -1 pour quitter */
static int roll(void) {
  /* a partir du niveau 2, le depart est tire au sort */
  int mid = (lvl == 2 || lvl == 5) ? 132 + (int)(eadk_random() % 57)
          : lvl > 2 ? (eadk_random() % 2 ? 140 : 180) : 160;
  int range = lvl == 1 ? 40 : 14;
  int pos = mid, spin = 0, power = 0, step = 4, before = 0;
  for (int i = 0; i < 10; i++) before += pin[i].up;
  gauge = -1;
  msg(0, "<> ^v  puis OK");
  for (int phase = 0; phase < 2; phase++) {
    while (down(eadk_key_ok)) eadk_timing_msleep(10);
    for (int t = 0; !down(eadk_key_ok); t++) {
      if (phase == 0 && t % 3 == 0) {
        if (down(eadk_key_back)) return -1;
        if (down(eadk_key_left) && pos > mid - range && pos > 120) pos -= 2;
        if (down(eadk_key_right) && pos < mid + range && pos < 200) pos += 2;
        if (down(eadk_key_up) && spin < 3) spin++;
        if (down(eadk_key_down) && spin > -3) spin--;
        char e[] = "Effet  0 ";
        e[6] = spin < 0 ? 'G' : spin > 0 ? 'D' : ' ';
        e[7] = '0' + (spin < 0 ? -spin : spin);
        msg(1, e);
      }
      if (phase == 1) {
        power += step;
        if (power >= 100 || power <= 0) step = -step;
        gauge = power;
      }
      moveBars();
      frame(true, pos*F, 222*F);
    }
  }
  int x = pos*F, y = 222*F, vx = 0, vy = -(48 + power*7/10);
  bool gutter = false, moving = true;
  for (int t = 0; moving; t++) {
    moveBars();
    int oldy = y;
    pw = power; bvx = vx; bvy = vy;
    if (t % 2 == 0) spin_a = (spin_a + 1) & 15;
    x += vx; y += vy;
    if (!gutter && t % 3 == 0) vx += spin;
    if (!gutter && (x < 112*F || x > 208*F)) {
      gutter = true; vx = 0; x = x < 160*F ? 106*F : 214*F;
    }
    moving = y > -10*F;
    for (int i = 0; i < nbar; i++) {
      int dx = x - bar[i].x;
      if (!gutter && oldy > bar[i].y && y <= bar[i].y && dx < 23*F && dx > -23*F) {
        msg(1, "BLOQUE !");
        eadk_timing_msleep(900);
        int up = 0;
        for (int k = 0; k < 10; k++) up += pin[k].up;
        return before - up;
      }
    }
    for (int i = 0; i < 10; i++) {
      Pin *p = &pin[i];
      if (moving && !gutter && hit(x, y, -vy, 14, p)) vx -= p->vx/6;
      if (p->fly) {
        p->fly--;
        p->x += p->vx; p->y += p->vy;
        if (p->x < 112*F || p->x > 208*F) p->vx = -p->vx/2;
        for (int j = 0; j < 10; j++)
          hit(p->x, p->y, isqrt(p->vx*p->vx + p->vy*p->vy), 12, &pin[j]);
        moving = true;
      }
    }
    frame(y > -10*F, x, y);
  }
  int left = 0;
  for (int i = 0; i < 10; i++) left += pin[i].up;
  gauge = -1;
  frame(false, 0, 0);
  return before - left;
}

static bool throwBall(int *n) {
  *n = roll();
  pw = -1;
  for (int i = 0; i < 6; i++) spk[i].t = 0;
  if (*n < 0) return false;
  rolls[nr++] = *n;
  board();
  int standing = 0;
  for (int i = 0; i < 10; i++) standing += pin[i].up;
  if (!standing) {
    fx = *n == 10 ? 2 : 1;
    for (fxt = 0; fxt < 80; fxt++) frame(false, 0, 0);
    fx = 0;
    frame(false, 0, 0);
  } else eadk_timing_msleep(700);
  return true;
}

static bool game(void) {
  int a, b, c;
  nr = 0;
  lvl = 1;
  nbar = 0;
    board();
  for (int f = 0; f < 10; f++) {
    lvl = f/2 + 1; /* un nouveau niveau toutes les 2 frames */
    nbar = lvl < 3 ? 0 : lvl == 3 ? 1 : 2;
    int v = lvl == 5 ? 28 : 16;
    bar[0] = (Bar){130*F, v, 130*F, {0, 0, 0, 0}};
    bar[1] = (Bar){190*F, -v*3/2, 160*F, {0, 0, 0, 0}};
    if (lvl == 3) bar[0].y = 145*F;
    board();
    setup();
    if (!throwBall(&a)) return false;
    if (f < 9) {
      if (a < 10 && !throwBall(&b)) return false;
    } else {
      if (a == 10) setup();
      if (!throwBall(&b)) return false;
      if (a == 10 && b == 10) setup();
      else if (a < 10 && a + b == 10) setup();
      if ((a == 10 || a + b == 10) && !throwBall(&c)) return false;
    }
  }
  return true;
}

/* Touche nouvellement enfoncee : 0 haut, 1 bas, 2 OK, 3 retour, -1 rien */
static int press(void) {
  static const eadk_key_t keys[4] = {eadk_key_up, eadk_key_down, eadk_key_ok, eadk_key_back};
  static int held = 0x0F;
  int found = -1;
  for (int i = 0; i < 4; i++) {
    bool d = down(keys[i]);
    if (d && !(held & (1 << i))) found = i;
    held = d ? held | (1 << i) : held & ~(1 << i);
  }
  return found;
}

static void screen(const char *title) {
  fill(0, 0, 320, 240, NAVY);
  fill(0, 0, 320, 34, 0xF81F);
  fill(0, 34, 320, 3, 0x07FF);
  label(title, 160 - 4*9, 10, eadk_color_white, 0xF81F);
}

static void button(const char *t, int y, bool sel) {
  eadk_color_t bg = sel ? 0xFEA0 : 0x2150;
  fill(4, y - 3, 92, 30, sel ? eadk_color_white : 0x07FF);
  fill(6, y - 1, 88, 26, bg);
  label(sel ? ">" : " ", 10, y + 5, eadk_color_black, bg);
  label(t, 26, y + 5, sel ? eadk_color_black : eadk_color_white, bg);
}

/* Vitrine animee : titre, quilles et boule qui tourne */
static void showcase(const char *name) {
  static const int8_t cs[16] = {20,18,14,8,0,-8,-14,-18,-20,-18,-14,-8,0,8,14,18};
  static int t;
  t++;
  eadk_timing_msleep(30);
  eadk_display_wait_for_vblank();
  for (y0 = 0; y0 < 240; y0 += BH) {
    for (int j = 0; j < 240; j += 16) rect(100, j, 220, 16, 0x1010 + (j/16)*0x0801);
    for (int i = 0; i < 9; i++) /* projecteurs */
      for (int j = 60; j < 190; j += 3)
        if (i % 4 == 1) rect(100 + i*24 - (j - 60)/5, j, (j - 60)*2/5 + 4, 1, 0x39B4);
    big("BOWLING", 108, 14, 0x8000);
    big("BOWLING", 105, 11, 0xFEA0);
    rect(100, 186, 220, 54, 0xDD0F);
    for (int i = 110; i < 320; i += 28) rect(i, 186, 1, 54, 0xBC0A);
    rect(100, 186, 220, 3, 0x07FF);
    for (int p = 0; p < 3; p++) { /* quilles */
      int x = 250 + p*24, y = 184 - (p == 1)*10;
      oval(x, y, 13, 4, 0x8A85);
      disc(x, y - 16, 12, eadk_color_white);
      rect(x - 5, y - 46, 11, 24, eadk_color_white);
      disc(x, y - 48, 8, eadk_color_white);
      rect(x - 5, y - 37, 11, 3, 0xF800);
    }
    oval(175, 196, 52, 8, 0x8A85);
    body(175, 140, 54, t/2);
    disc(152, 115, 5, eadk_color_white);
    for (int k = 0; k < 3; k++) { /* les trous tournent */
      int a = (t/2 + k*5) & 15;
      disc(182 + cs[a], 132 + cs[(a + 12) & 15], 6, eadk_color_black);
    }
    eadk_display_push_rect((eadk_rect_t){100, y0, 220, BH}, buf);
  }
  text(name, 6, 212);
}

static void skins(void) {
  fill(0, 0, 100, 240, NAVY);
  int old = -1;
  while (true) {
    if (old != skin) {
      int top = skin - 2;
      if (top < 0) top = 0;
      if (top > NSK - 6) top = NSK - 6;
      for (int i = 0; i < 6; i++) button(sk[top + i].name, 8 + i*32, top + i == skin);
      old = skin;
    }
    char n[] = "00/24";
    n[0] = '0' + (skin + 1)/10; n[1] = '0' + (skin + 1)%10;
    showcase(n);
    int k = press();
    if (k == 0) skin = (skin + NSK - 1) % NSK;
    else if (k == 1) skin = (skin + 1) % NSK;
    else if (k >= 2) return;
  }
}

static void number(int n, int x, int y, eadk_color_t bg) {
  char t[] = "  0";
  if (n >= 100) t[0] = '0' + n/100;
  if (n >= 10) t[1] = '0' + n/10%10;
  t[2] = '0' + n%10;
  label(t, x, y, eadk_color_black, bg);
}

static void scores(void) {
  static const eadk_color_t medal[5] = {0xFEA0, 0xC618, 0xCBE6, 0xFFFF, 0xFFFF};
  screen("SCORES");
  for (int i = 0; i < 5; i++) {
    char rank[] = "1.";
    rank[0] += i;
    fill(60, 50 + i*34, 200, 28, medal[i]);
    label(rank, 74, 57 + i*34, eadk_color_black, medal[i]);
    number(best[i], 210, 57 + i*34, medal[i]);
  }
  while (press() < 2) eadk_timing_msleep(20);
}

static void record(int n) {
  for (int i = 0; i < 5; i++)
    if (n > best[i]) { int t = best[i]; best[i] = n; n = t; }
}

int main(int argc, char *argv[]) {
  static const char *items[3] = {"Jouer", "Skins", "Scores"};
  int sel = 0;
  while (true) {
    fill(0, 0, 100, 240, NAVY);
    int old = -1, k = -1;
    while (k < 2) {
      if (old != sel) {
        for (int i = 0; i < 3; i++) button(items[i], 52 + i*44, i == sel);
        old = sel;
      }
      showcase("OK = choisir");
      k = press();
      if (k == 0) sel = (sel + 2) % 3;
      else if (k == 1) sel = (sel + 1) % 3;
    }
    if (k == 3) return 0;
    if (sel == 1) skins();
    else if (sel == 2) scores();
    else {
      pw = -1;
      fill(0, 0, 320, 240, NAVY);
      if (game()) {
        record(last_total);
        msg(0, "Fini !");
        msg(1, "OK = menu");
        while (press() != 2) eadk_timing_msleep(20);
      }
    }
  }
}
