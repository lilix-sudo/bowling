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

/* Efface une zone en redessinant piste et rigoles */
static void erase(int x, int y, int w, int h) {
  for (int i = x; i < x + w; i++) {
    eadk_color_t c = (i < 100 || i >= 220) ? eadk_color_black
                   : (i < 112 || i >= 208) ? GUTTER : LANE;
    rect(i, y, 1, h, c);
  }
}

static void disc(int x, int y, int r, eadk_color_t c) {
  for (int j = -r; j <= r; j++) {
    int i = 0;
    while ((i+1)*(i+1) + j*j <= r*r) i++;
    rect(x - i, y + j, 2*i + 1, 1, c);
  }
}

static void drawPin(const Pin *p) {
  disc(p->x/F, p->y/F, 5, eadk_color_white);
  disc(p->x/F, p->y/F, 2, 0xF800);
}

static void setup(void) {
  int n = 0;
  for (int r = 0; r < 4; r++)
    for (int i = 0; i <= r; i++)
      pin[n++] = (Pin){(160 - 11*r + 22*i)*F, (70 - 17*r)*F, 0, 0, 1, 0};
}

static void table(void) {
  erase(100, 0, 120, 240);
  for (int i = 0; i < 10; i++) if (pin[i].up) drawPin(&pin[i]);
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
  text("< > : place", 224, 80);
  text("^ v : effet", 224, 100);
  text("OK : force", 224, 120);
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
    text(s, 232, 150);
    erase(112, 210, 96, 24);
    disc(pos, 222, 9, 0x001F);
    eadk_timing_msleep(80);
  }
  while (down(eadk_key_ok)) eadk_timing_msleep(10);
  while (!down(eadk_key_ok)) {
    power += step;
    if (power >= 100 || power <= 0) step = -step;
    rect(260, 176, 16, 60, GUTTER);
    rect(260, 236 - power*6/10, 16, power*6/10, power > 80 ? 0xF800 : 0x07E0);
    eadk_timing_msleep(25);
  }
  int x = pos*F, y = 222*F, vx = 0, vy = -(48 + power*7/10);
  bool gutter = false, moving = true;
  for (int t = 0; moving; t++) {
    erase(x/F - 9, y/F - 9, 19, 19);
    for (int i = 0; i < 10; i++)
      if (pin[i].fly) erase(pin[i].x/F - 5, pin[i].y/F - 5, 11, 11);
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
    for (int i = 0; i < 10; i++) if (pin[i].up || pin[i].fly) drawPin(&pin[i]);
    if (y > -10*F) disc(x/F, y/F, 8, 0x001F);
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
    text(*n == 10 ? "STRIKE !" : "SPARE !", 236, 40);
    eadk_timing_msleep(1200);
    rect(220, 40, 100, 20, eadk_color_black);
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
    text("Fini ! OK", 228, 40);
    text("= rejouer", 228, 56);
    while (!down(eadk_key_ok)) {
      if (down(eadk_key_back)) return 0;
      eadk_timing_msleep(20);
    }
  }
  return 0;
}
