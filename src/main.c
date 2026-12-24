#include <eadk.h>

const char eadk_app_name[] __attribute__((section(".rodata.eadk_app_name"))) = "Bowling";
const uint32_t eadk_api_level __attribute__((section(".rodata.eadk_api_level"))) = 0;

#define LANE 0xDD0F
#define GUTTER 0x4208
#define F 16 /* virgule fixe */

typedef struct { int x, y, vx, vy, up, fly; } Pin;
static Pin pin[10];
static int rolls[21], nr;

static void rect(int x, int y, int w, int h, eadk_color_t c) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > 320) w = 320 - x;
  if (y + h > 240) h = 240 - y;
  if (w > 0 && h > 0) eadk_display_push_rect_uniform((eadk_rect_t){x, y, w, h}, c);
}

static void text(const char *s, int x, int y) {
  eadk_display_draw_string(s, (eadk_point_t){x, y}, false, eadk_color_white, eadk_color_black);
}

static bool down(eadk_key_t key) {
  return eadk_keyboard_key_down(eadk_keyboard_scan(), key);
}

#define CX 210 /* centre de la vue 3D */

/* Perspective : echelle (sur 256) selon la profondeur */
static int scale(int wy) { return 256*90 / (222*F - wy + 90*F > 0 ? (222*F - wy)/F + 90 : 1); }
static int px(int wx, int s) { return CX + (wx - 160*F)*s*2 / (256*F); }
static int py(int s) { return 10 + 210*s/256; }

static void span(int y, int l, int r, int x0, int x1, eadk_color_t c) {
  if (l < x0) l = x0;
  if (r > x1) r = x1;
  rect(l, y, r - l, 1, c);
}

/* Efface une zone en redessinant le decor en perspective */
static void erase(int x, int y, int w, int h) {
  int x1 = x + w > 320 ? 320 : x + w;
  if (x < 100) x = 100;
  for (int j = y < 0 ? 0 : y; j < y + h && j < 240; j++) {
    span(j, x, x1, x, x1, eadk_color_black);
    if (j < 68) continue;
    int k = (j - 10)*256/210;
    int g = 60*2*k/256, l = 48*2*k/256;
    span(j, CX - g, CX + g, x, x1, GUTTER);
    span(j, CX - l, CX + l, x, x1, LANE);
  }
}

static void disc(int x, int y, int r, eadk_color_t c) {
  for (int j = -r; j <= r; j++) {
    int i = 0;
    while ((i+1)*(i+1) + j*j <= r*r) i++;
    rect(x - i, y + j, 2*i + 1, 1, c);
  }
}

static eadk_rect_t box[10];

static void drawPin(int n) {
  const Pin *p = &pin[n];
  int s = scale(p->y), r = 14*s/256, x = px(p->x, s);
  int y = py(s) - p->fly*(24 - p->fly)*s/(8*256); /* la quille saute */
  if (r < 3) r = 3;
  disc(x, y - r, r, eadk_color_white);
  rect(x - r/2, y - 4*r, 2*(r/2) + 1, 3*r, eadk_color_white);
  disc(x, y - 4*r, r*2/3, eadk_color_white);
  rect(x - r/2, y - 3*r, 2*(r/2) + 1, 2, 0xF800);
  box[n] = (eadk_rect_t){x - r, y - 5*r, 2*r + 1, 5*r + 1};
}

static void erasePin(int n) {
  if (box[n].width) erase(box[n].x, box[n].y, box[n].width, box[n].height);
  box[n].width = 0;
}

static void drawBall(int x, int y, eadk_rect_t *b) {
  int s = scale(y), r = 16*s/256, cx = px(x, s), cy = py(s) - r;
  disc(cx, cy, r, 0x001F);
  disc(cx - r/3, cy - r/3, r/5, 0x7DFF);
  *b = (eadk_rect_t){cx - r, cy - r, 2*r + 1, 2*r + 1};
}

/* Dessine du fond vers l'avant */
static void scene(bool ball, int x, int y, eadk_rect_t *b) {
  for (int i = 9; i >= 0; i--) {
    if (ball && y < pin[i].y) { drawBall(x, y, b); ball = false; }
    if (pin[i].up || pin[i].fly) drawPin(i);
  }
  if (ball) drawBall(x, y, b);
}

static void setup(void) {
  int n = 0;
  for (int r = 0; r < 4; r++)
    for (int i = 0; i <= r; i++)
      pin[n++] = (Pin){(160 - 11*r + 22*i)*F, (70 - 17*r)*F, 0, 0, 1, 0};
}

static void table(void) {
  erase(100, 0, 220, 240);
  for (int i = 0; i < 10; i++) box[i].width = 0;
  scene(false, 0, 0, 0);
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
  return true;
}

static void cell(int n, char *c) {
  *c = n == 10 ? 'X' : n == 0 ? '-' : '0' + n;
}

static void board(void) {
  int i = 0, total = 0;
  rect(0, 0, 100, 240, eadk_color_black);
  text("BOWLING", 24, 4);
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
    text(s, 0, 24 + f*20);
    i += used;
  }
}

/* Un lancer : renvoie le nombre de quilles tombees, -1 pour quitter */
static int roll(void) {
  int pos = 160, spin = 0, power = 0, step = 4, before = 0;
  for (int i = 0; i < 10; i++) before += pin[i].up;
  table();
  eadk_rect_t b = {0, 0, 0, 0};
  text("< > place  ^ v effet", 140, 2);
  text("OK : force", 175, 18);
  while (down(eadk_key_ok)) eadk_timing_msleep(10);
  while (!down(eadk_key_ok)) {
    if (down(eadk_key_back)) return -1;
    if (down(eadk_key_left) && pos > 120) pos -= 2;
    if (down(eadk_key_right) && pos < 200) pos += 2;
    if (down(eadk_key_up) && spin < 3) spin++;
    if (down(eadk_key_down) && spin > -3) spin--;
    char s[] = "Effet  0 ";
    s[6] = spin < 0 ? 'G' : spin > 0 ? 'D' : ' ';
    s[7] = '0' + (spin < 0 ? -spin : spin);
    text(s, 178, 34);
    erase(b.x, b.y, b.width, b.height);
    drawBall(pos*F, 222*F, &b);
    eadk_timing_msleep(80);
  }
  while (down(eadk_key_ok)) eadk_timing_msleep(10);
  while (!down(eadk_key_ok)) {
    power += step;
    if (power >= 100 || power <= 0) step = -step;
    rect(300, 60, 12, 60, GUTTER);
    rect(300, 120 - power*6/10, 12, power*6/10, power > 80 ? 0xF800 : 0x07E0);
    eadk_timing_msleep(25);
  }
  int x = pos*F, y = 222*F, vx = 0, vy = -(48 + power*7/10);
  bool gutter = false, moving = true;
  for (int t = 0; moving; t++) {
    erase(b.x, b.y, b.width, b.height);
    for (int i = 0; i < 10; i++)
      if (pin[i].fly) erasePin(i);
    x += vx; y += vy;
    if (!gutter && t % 3 == 0) vx += spin;
    if (!gutter && (x < 112*F || x > 208*F)) {
      gutter = true; vx = 0; x = x < 160*F ? 106*F : 214*F;
    }
    moving = y > -10*F;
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
    scene(y > -10*F, x, y, &b);
    eadk_timing_msleep(25);
  }
  int left = 0;
  for (int i = 0; i < 10; i++) left += pin[i].up;
  table();
  return before - left;
}

static bool throwBall(int *n) {
  *n = roll();
  if (*n < 0) return false;
  rolls[nr++] = *n;
  board();
  int standing = 0;
  for (int i = 0; i < 10; i++) standing += pin[i].up;
  if (!standing) {
    text(*n == 10 ? "STRIKE !" : "SPARE !", 180, 34);
    eadk_timing_msleep(1200);
    erase(100, 34, 220, 18);
  } else eadk_timing_msleep(700);
  return true;
}

static bool game(void) {
  int a, b, c;
  nr = 0;
  eadk_display_push_rect_uniform(eadk_screen_rect, eadk_color_black);
  board();
  for (int f = 0; f < 10; f++) {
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

int main(int argc, char *argv[]) {
  while (game()) {
    text("Fini ! OK", 180, 2);
    text("= rejouer", 180, 18);
    while (!down(eadk_key_ok)) {
      if (down(eadk_key_back)) return 0;
      eadk_timing_msleep(20);
    }
  }
  return 0;
}
