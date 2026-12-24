/* See include/ui_kit.h */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "../include/ui_kit.h"

extern const unsigned char ui_font_cinzel_bold[], ui_font_cinzel_semi[], ui_font_sans_medium[], ui_font_sans_bold[]; /* ui_fonts.c */
extern const size_t ui_font_cinzel_bold_size, ui_font_cinzel_semi_size, ui_font_sans_medium_size, ui_font_sans_bold_size;

/* ---- pixels ---------------------------------------------------------------------------------------------------------- */
static inline void blend(uint32_t *d, uint32_t rgb, uint32_t a) {
    const uint32_t ia = 255 - a, v = *d;
    uint32_t out = 0;
    for (int ch = 0; ch < 24; ch += 8) out |= ((((rgb >> ch) & 255) * a + ((v >> ch) & 255) * ia + 127) / 255) << ch;
    *d = out | (a + ((v >> 24) * ia + 127) / 255) << 24;
}
static inline void put(UiCanvas *c, int x, int y, uint32_t rgb, int a) {
    if (a > 0 && x >= 0 && y >= 0 && x < c->w && y < c->h) blend(&c->px[y * c->stride + x], rgb, (uint32_t)(a > 255 ? 255 : a));
}
static inline uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int ch = 0; ch < 24; ch += 8) {
        const float p = (float)((a >> ch) & 255), q = (float)((b >> ch) & 255);
        out |= (uint32_t)(p + (q - p) * t + 0.5f) << ch;
    }
    return out;
}

/* ---- letters --------------------------------------------------------------------------------------------------------- */
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER; /* a FreeType face has one user at a time */
static FT_Library s_ft;
static FT_Face s_face[UI_FONT_COUNT], s_other;
static int s_state; /* 1 ready, -1 failed */

static int init_locked(void) {
    if (s_state) return s_state > 0;
    s_state = -1;
    const struct { const unsigned char *data; size_t size; } f[UI_FONT_COUNT] = {
        {ui_font_cinzel_bold, ui_font_cinzel_bold_size}, {ui_font_cinzel_semi, ui_font_cinzel_semi_size},
        {ui_font_sans_medium, ui_font_sans_medium_size}, {ui_font_sans_bold, ui_font_sans_bold_size}};
    if (FT_Init_FreeType(&s_ft)) return 0;
    for (int i = 0; i < UI_FONT_COUNT; i++)
        if (FT_New_Memory_Face(s_ft, f[i].data, (FT_Long)f[i].size, 0, &s_face[i])) return 0;
    s_state = 1;
    return 1;
}
int ui_kit_init(void) {
    pthread_mutex_lock(&s_lock);
    const int ok = init_locked();
    pthread_mutex_unlock(&s_lock);
    return ok;
}
void ui_kit_fallback_font(const void *data, size_t size) {
    pthread_mutex_lock(&s_lock);
    if (init_locked() && !s_other && FT_New_Memory_Face(s_ft, (const FT_Byte *)data, (FT_Long)size, 0, &s_other)) s_other = NULL;
    pthread_mutex_unlock(&s_lock);
}

static uint32_t next_utf8(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = *s++;
    int extra = c < 0xC0 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    if (extra) c &= 0x3F >> extra;
    for (int i = 0; i < extra && (*s & 0xC0) == 0x80; i++) c = (c << 6) | (*s++ & 0x3F);
    *p = (const char *)s;
    return c;
}
static FT_GlyphSlot glyph(UiFont font, int px, uint32_t ch, int render) {
    FT_Face face = s_face[font];
    if (!FT_Get_Char_Index(face, ch) && s_other && FT_Get_Char_Index(s_other, ch)) face = s_other;
    FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
    if (FT_Load_Char(face, ch, (render ? FT_LOAD_RENDER : FT_LOAD_DEFAULT) | FT_LOAD_NO_HINTING)) return NULL;
    return face->glyph;
}
/* the shared walk over a line: `top` == `bottom` for one tone. draw 0: only measured (26.6 kept to the end) */
static int line(UiCanvas *c, UiFont font, int px, int x, int y, uint32_t top, uint32_t bottom, int alpha, const char *text, int max_x, int draw) {
    pthread_mutex_lock(&s_lock);
    if (!init_locked()) {
        pthread_mutex_unlock(&s_lock);
        return x;
    }
    long pen = (long)x << 6;
    for (const char *p = text; *p && *p != '\n';) {
        const FT_GlyphSlot g = glyph(font, px, next_utf8(&p), draw);
        if (!g) continue;
        const long adv = g->linearHoriAdvance >> 10; /* 16.16 to 26.6 */
        if (draw && ((pen + adv) >> 6) > max_x) break;
        if (draw) {
            const int gx = (int)((pen + 32) >> 6) + g->bitmap_left;
            for (int r = 0; r < (int)g->bitmap.rows; r++) {
                const int py = y - g->bitmap_top + r;
                if (py < 0 || py >= c->h) continue;
                uint32_t rgb = top;
                if (top != bottom) {
                    float t = 1.f - (float)(y - py) / ((float)px * 0.74f);
                    rgb = mix(top, bottom, t < 0 ? 0 : t > 1 ? 1 : t);
                }
                const unsigned char *src = g->bitmap.buffer + r * g->bitmap.pitch;
                for (int i = 0; i < (int)g->bitmap.width; i++)
                    if (src[i]) put(c, gx + i, py, rgb, src[i] * alpha / 255);
            }
        }
        pen += adv;
    }
    pthread_mutex_unlock(&s_lock);
    return (int)((pen + 32) >> 6);
}
int ui_text_width(UiFont font, int px, const char *text) { return line(NULL, font, px, 0, 0, 0, 0, 0, text, 0, 0); }
int ui_text(UiCanvas *c, UiFont font, int px, int x, int y, uint32_t rgb, const char *text, int max_x) {
    return line(c, font, px, x, y, rgb, rgb, 255, text, max_x, 1);
}
int ui_text_right(UiCanvas *c, UiFont font, int px, int right, int y, uint32_t rgb, const char *text) {
    const int x = right - ui_text_width(font, px, text);
    ui_text(c, font, px, x, y, rgb, text, right + 2);
    return x;
}
void ui_text_center(UiCanvas *c, UiFont font, int px, int cx, int y, uint32_t rgb, const char *text) {
    ui_text(c, font, px, cx - ui_text_width(font, px, text) / 2, y, rgb, text, c->w);
}
int ui_text_wrap(UiCanvas *c, UiFont font, int px, int x, int y, int width, int line_h, uint32_t rgb, const char *text) {
    char buf[512];
    size_t n = 0;
    const char *p = text;
    while (*p) {
        const char *e = p;
        while (*e && *e != ' ' && *e != '\n') e++;
        const size_t word = (size_t)(e - p), space = n ? 1 : 0;
        if (n + space + word + 1 > sizeof(buf)) break;
        const size_t before = n;
        if (space) buf[n++] = ' ';
        memcpy(buf + n, p, word);
        n += word, buf[n] = 0;
        if (before && ui_text_width(font, px, buf) > width) {
            buf[before] = 0;
            ui_text(c, font, px, x, y, rgb, buf, x + width + px);
            y += line_h;
            memcpy(buf, p, word);
            n = word, buf[n] = 0;
        }
        if (*e == '\n') {
            ui_text(c, font, px, x, y, rgb, buf, x + width + px);
            y += line_h, n = 0, buf[0] = 0;
        }
        p = *e ? e + 1 : e;
    }
    if (n) ui_text(c, font, px, x, y, rgb, buf, x + width + px), y += line_h;
    return y;
}
int ui_text_metal(UiCanvas *c, UiFont font, int px, int x, int y, uint32_t top, uint32_t bottom, const char *text) {
    const int d = px / 28 + 1;
    line(c, font, px, x + d, y + d, 0, 0, 200, text, c->w, 1);
    line(c, font, px, x + 2 * d, y + 2 * d, 0, 0, 90, text, c->w, 1);
    return line(c, font, px, x, y, top, bottom, 255, text, c->w, 1);
}

/* ---- shapes ---------------------------------------------------------------------------------------------------------- */
void ui_clear(UiCanvas *c) {
    for (int y = 0; y < c->h; y++) memset(c->px + y * c->stride, 0, (size_t)c->w * 4);
}
void ui_rect(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha) {
    for (int r = y; r < y + h; r++)
        for (int i = x; i < x + w; i++) put(c, i, r, rgb, alpha);
}
void ui_fade_right(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha) {
    for (int i = 0; i < w; i++) {
        const float t = 1.f - (float)i / (float)w;
        const int a = (int)((float)alpha * t * (2.f - t));
        for (int r = y; r < y + h; r++) put(c, x + i, r, rgb, a);
    }
}
void ui_frame(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha, int t) {
    ui_rect(c, x, y, w, t, rgb, alpha);
    ui_rect(c, x, y + h - t, w, t, rgb, alpha);
    ui_rect(c, x, y + t, t, h - 2 * t, rgb, alpha);
    ui_rect(c, x + w - t, y + t, t, h - 2 * t, rgb, alpha);
}
void ui_diamond(UiCanvas *c, int cx, int cy, int r, uint32_t rgb, int alpha) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            const float d = (float)r + 0.5f - (float)(abs(x) + abs(y));
            if (d > 0) put(c, cx + x, cy + y, rgb, d < 1 ? (int)((float)alpha * d) : alpha);
        }
}
void ui_arrow(UiCanvas *c, int cx, int cy, int r, int dir, uint32_t rgb) {
    for (int a = -r; a <= r; a++) /* along the arrow */
        for (int b = -r; b <= r; b++) {
            const float half = (float)(r - a) * 0.5f; /* the point is at a = r */
            const float d = half - (float)abs(b) + 0.5f;
            if (d <= 0) continue;
            const int al = d < 1 ? (int)(255 * d) : 255;
            const int x = dir == 0 ? -a : dir == 1 ? a : b, y = dir == 2 ? -a : dir == 3 ? a : b;
            put(c, cx + x, cy + y, rgb, al);
        }
}
void ui_key_band(UiCanvas *c, int x, int y, int w, int unit, uint32_t rgb, int alpha) {
    static const char *const k[7] = {"11111110", "10000010", "10111010", "10100010", "10111110", "10000000", "11111111"};
    for (int r = 0; r < 7 * unit; r++)
        for (int i = 0; i < w; i++)
            if (k[r / unit][i / unit % 8] == '1') put(c, x + i, y + r, rgb, alpha);
}
int ui_button(UiCanvas *c, int x, int y, int px, const char *button, const char *text) {
    const int r = px * 2 / 3, tw = ui_text_width(UI_STRONG, px * 5 / 6, button);
    const int w = tw + px > 2 * r ? tw + px : 2 * r, cy = y - px / 3;
    for (int j = -r; j <= r; j++)
        for (int i = 0; i < w; i++) { /* a pill: a circle for one letter */
            const float dx = i < r ? (float)(r - i) - 0.5f : i >= w - r ? (float)(i - (w - r)) + 0.5f : 0.f;
            const float d = (float)r - sqrtf(dx * dx + (float)(j * j));
            if (d > 0) put(c, x + i, cy + j, UI_BONE, d < 1 ? (int)(225 * d) : 225);
        }
    ui_text(c, UI_STRONG, px * 5 / 6, x + (w - tw) / 2, y - px / 14, UI_STONE, button, c->w);
    return ui_text(c, UI_BODY, px, x + w + px / 2, y, UI_BONE, text, c->w) + px * 5 / 4;
}

/* ---- pictures made of noise ------------------------------------------------------------------------------------------ */
static inline uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rnd(int x, int y) { return (float)(hash2(x, y) & 0xffff) / 65535.f; }
static float noise(float x, float y) {
    const int xi = (int)floorf(x), yi = (int)floorf(y);
    float u = x - (float)xi, v = y - (float)yi;
    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
    const float a = rnd(xi, yi), b = rnd(xi + 1, yi), d = rnd(xi, yi + 1), e = rnd(xi + 1, yi + 1);
    return a + (b - a) * u + (d - a) * v + (a - b - d + e) * u * v;
}
static float fbm(float x, float y, int octaves) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < octaves; i++, a *= 0.5f, x = x * 2.03f + 17.1f, y = y * 2.03f + 9.2f) s += a * noise(x, y);
    return s;
}
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float smooth(float a, float b, float v) {
    const float t = clampf((v - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
static inline uint32_t pack(float r, float g, float b) {
    return 0xff000000u | UI_RGB((uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
}

void ui_stone_panel(UiCanvas *c) {
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) {
            const float n = fbm((float)x * 0.012f, (float)y * 0.012f, 4), g = rnd(x, y);
            const float edge = (float)y / (float)c->h, v = 13.f + 16.f * n + 2.f * g + 9.f * (1 - edge) * (1 - edge);
            c->px[y * c->stride + x] = pack(v * 1.06f, v * 0.93f, v * 0.86f);
        }
    const uint32_t bronze = UI_BRONZE;
    ui_frame(c, 0, 0, c->w, c->h, 0, 255, 2);
    ui_frame(c, 2, 2, c->w - 4, c->h - 4, bronze, 255, 2);
    ui_frame(c, 8, 8, c->w - 16, c->h - 16, bronze, 110, 1);
}

/* sharp crests instead of round hills */
static float crags(float x, float y, int octaves) {
    float s = 0, a = 0.5f, keep = 1;
    for (int i = 0; i < octaves; i++, a *= 0.5f, x = x * 2.07f + 11.3f, y = y * 2.07f + 5.7f) {
        const float n = 1.f - fabsf(2.f * noise(x, y) - 1.f);
        s += a * n * n * keep, keep = n;
    }
    return s;
}
/* the ridge of a mountain at x (0 to 1 across the picture): its height, from 0 at the bottom to 1 at the top */
static float ridge(float x, float peak, float height, float width, float rough, int seed) {
    const float d = fabsf(x - peak) / width;
    const float shape = height * (0.55f * expf(-d * 2.9f) + 0.45f / (1 + d * d * 4.5f));
    return shape + rough * (crags(x * 7.f + (float)seed, (float)seed * 3.1f, 6) - 0.32f) * smooth(0.0f, 0.22f, d);
}
/* ---- the city of the gods on the summit --------------------------------------------------------------------------------
 * A shape asked point by point (16 to a pixel), in 1080p pixels from the middle of the levelled summit, v upwards. */
#define SUMMIT 0.665f
typedef struct { float r, g, b; } Lit;
/* a row of n columns over [-half, half], from v0 to v1, w wide: the shaft at u (its shading in *k), or not */
static int columns(float u, float v, float half, int n, float v0, float v1, float w, float *k) {
    const float step = 2 * half / (float)(n - 1), i = roundf((u + half) / step), t = (v - v0) / (v1 - v0);
    if (t < 0 || t > 1 || i < 0 || i > (float)(n - 1)) return 0;
    const float d = u + half - i * step, cap = w * 0.30f;
    float r = 0.5f * w * (1.f - 0.17f * t * t);                     /* thinner at the top */
    if (v > v1 - cap * 1.5f || v < v0 + cap * 0.8f) r = 0.5f * w * 1.32f; /* the capital and the base */
    *k = d / r;
    return fabsf(d) <= r;
}
/* a temple's front: steps, columns, the beam they carry, the pediment. 0 nothing, 1 stone (*k: how much light it takes), 2 the light inside */
static int temple(float u, float v, float half, float tall, int n, float *k) {
    const float a = fabsf(u), step = tall * 0.045f, beam = tall * 0.17f, w = half * 1.02f / (float)n, eaves = half * 1.13f;
    if (v < 0) return 0;
    if (v < 3 * step) {
        const int s = (int)(v / step);
        *k = v - (float)s * step > step * 0.62f ? 0.42f : 0.10f;
        return a <= half * (1.22f - 0.05f * (float)s);
    }
    v -= 3 * step;
    if (v < tall) {
        float c;
        if (columns(u, v, half - w * 0.5f, n, 0, tall, w, &c)) {
            *k = 0.10f + 0.55f * powf(fabsf(c), 3) + 0.05f * cosf(c * 14.f);
            return 1;
        }
        return a <= half - w * 0.5f ? 2 : 0;
    }
    v -= tall;
    if (v < beam) {
        const float t = v / beam, tri = fabsf(fmodf(a * (float)n / half * 1.0f, 1.f) - 0.5f);
        *k = t < 0.36f ? 0.17f : t < 0.42f ? 0.45f : t < 0.84f ? (tri < 0.20f ? 0.22f : 0.07f) : 0.55f;
        return a <= (t < 0.84f ? half * 1.04f : eaves);
    }
    v -= beam;
    const float rise = eaves * 0.36f, edge = rise * (1.f - a / eaves), rim = tall * 0.055f;
    if (v <= edge && a <= eaves) {
        *k = v > edge - rim * 0.5f ? 1.0f : v > edge - rim * 1.5f ? 0.20f : v < rim * 0.5f ? 0.40f : 0.06f + 0.10f * (1.f - a / eaves);
        return 1;
    }
    /* the ornaments on the three corners */
    const float o = tall * 0.075f, top = v - rise, side = a - eaves + o * 0.6f;
    *k = 0.75f;
    if (top > -o && top < o * 1.9f && a < o * (0.75f - 0.33f * top / o)) return 1;
    return v > 0 && v < o * 1.7f && fabsf(side) < o * (0.6f - 0.3f * v / o);
}
/* what is at (u, v): 0 the sky or the rock behind */
static int city(float u, float v, Lit *l) {
    float k = 0, warm = 0;
    int what = 0;
    const float a = fabsf(u);
    /* the great temple; two lower ones beside it; a colonnade that joins them, behind */
    if ((what = temple(u, v - 16, 47, 47, 8, &k))) warm = clampf(1.f - (v - 16) / 62.f, 0, 1);
    if (!what && (what = temple(a - 77, v - 6, 19, 25, 4, &k))) warm = clampf(1.f - (v - 6) / 34.f, 0, 1) * 0.75f;
    if (!what && a < 112 && v >= 6 && v < 27 && a > 46) {
        what = columns(a - 82, v, 29, 9, 8, 22, 2.6f, &k) ? 1 : v > 22 || v < 8 ? 1 : 2;
        k = v > 25.5f ? 0.8f : what == 1 && v < 22 ? 0.08f + 0.4f * k * k : 0.14f, warm = 0.35f;
    }
    /* the terraces: two walls of cut stone, wider below, and the stair up the middle */
    if (!what || v < 6) {
        const int low = v < -9;
        const float up = low ? -9.f : a < 62 ? 16.f : 6.f, wall = low ? 126.f + (-9 - v) * 0.10f : a < 62 ? 62.f : 114.f + (6 - v) * 0.10f;
        if (v <= up && a <= wall && v > -46) {
            const float row = floorf(v / 5.f), across = u / 11.f + (((int)row & 1) ? 0.5f : 0.f);
            const float joint = v / 5.f - row < 0.13f || across - floorf(across) < 0.05f ? -0.05f : 0.f;
            what = 1, warm = 0;
            k = up - v < 1.4f ? 0.85f : up - v < 4.f ? 0.10f : 0.15f + joint + 0.05f * rnd((int)floorf(across), (int)row);
            k *= 1.f - 0.3f * clampf((up - v) / 40.f, 0, 1);
            const float stair = 9.f + (16.f - v) * 0.22f;
            if (a < stair) k = fmodf(v + 60.f, 2.4f) < 1.1f ? 0.52f * (1.f - 0.5f * a / stair) : 0.12f;
            else if (a < stair + 2.6f) k = 0.30f;
            /* it goes into the rock below, unevenly */
            if (v < -20.f - 22.f * noise(u * 0.11f, 3.7f)) what = 0;
        }
    }
    if (!what) return 0;
    if (what == 2) *l = (Lit){196 + 59 * warm, 84 + 112 * warm, 24 + 74 * warm * warm};
    else *l = (Lit){17 + 205 * k, 11 + 108 * k, 10 + 54 * k};
    return 1;
}
static void acropolis(UiCanvas *c, float cx, float cy, float s) {
    const int x0 = (int)(cx - 150 * s), x1 = (int)(cx + 150 * s), y0 = (int)(cy - 130 * s), y1 = (int)(cy + 60 * s);
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < c->h; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < c->w; x++) {
            Lit sum = {0, 0, 0}, l;
            int n = 0;
            for (int i = 0; i < 16; i++)
                if (city(((float)x + ((float)(i & 3) + 0.5f) / 4 - cx) / s, (cy - (float)y - ((float)(i >> 2) + 0.5f) / 4) / s, &l))
                    sum.r += l.r, sum.g += l.g, sum.b += l.b, n++;
            uint32_t *d = &c->px[y * c->stride + x];
            const float keep = (float)(16 - n) / 16, u = ((float)x - cx) / s, v = (cy - (float)y) / s;
            /* fires at the ends of the terrace, and the light that spills from the columns */
            float glow = 0;
            for (int i = -1; i <= 1; i += 2) {
                const float du = u - (float)i * 121.f, dv = v + 4.f;
                glow += 1.1f * expf(-(du * du + dv * dv * (dv > 0 ? 0.45f : 1.6f)) / 9.f) + 0.30f * expf(-(du * du + dv * dv) / 260.f);
            }
            const float spill = 0.20f * expf(-(u * u / 3200.f + (v - 36) * (v - 36) / 900.f));
            *d = pack(sum.r / 16 + keep * (float)(*d & 255) + 255 * glow + 150 * spill,
                      sum.g / 16 + keep * (float)((*d >> 8) & 255) + 150 * glow * (0.6f + 0.4f * clampf(glow, 0, 1)) + 78 * spill,
                      sum.b / 16 + keep * (float)((*d >> 16) & 255) + 62 * glow * clampf(glow, 0, 1) + 30 * spill);
        }
}

void ui_backdrop(UiCanvas *c) {
    const int w = c->w, h = c->h;
    float *top[3];
    for (int k = 0; k < 3; k++) {
        if (!(top[k] = malloc(sizeof(float) * (size_t)w))) {
            for (int i = 0; i < k; i++) free(top[i]);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) c->px[y * c->stride + x] = 0xff000000u | UI_STONE;
            return;
        }
        static const struct { float peak, height, width, rough; int seed; } m[3] = {
            {0.705f, 0.90f, 0.36f, 0.13f, 3}, {0.95f, 0.42f, 0.36f, 0.20f, 11}, {0.38f, 0.23f, 0.60f, 0.16f, 23}};
        for (int x = 0; x < w; x++) {
            float v = ridge((float)x / (float)w, m[k].peak, m[k].height, m[k].width, m[k].rough, m[k].seed);
            if (k == 0) { /* its summit levelled for the city, and broken rock below it */
                const float fx = (float)x / (float)w, off = fabsf(fx - m[0].peak) / 0.07f;
                v += 0.050f * (crags(fx * 34.f, 2.7f, 4) - 0.40f) * smooth(0.95f, 1.5f, off);
                if (v > SUMMIT) v = SUMMIT;
            }
            top[k][x] = v * (float)h;
        }
    }
    /* the sky at a third of the size: clouds are soft */
    const int sw = w / 3 + 2, sh = h / 3 + 2;
    float *cloud = malloc(sizeof(float) * (size_t)sw * (size_t)sh);
    if (cloud)
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++) {
                const float u = (float)x * 3.f / (float)h, v = (float)y * 3.f / (float)h;
                const float warp = fbm(u * 2.1f + 4.f, v * 3.2f, 3);
                cloud[y * sw + x] = fbm(u * 1.9f + warp * 1.3f, v * 4.4f + warp * 1.1f, 5);
            }
    const float peak_x = 0.705f * (float)w, peak_y = (float)h - top[0][(int)peak_x];
    for (int y = 0; y < h; y++) {
        const float fy = (float)y / (float)h, up = (float)(h - y);
        for (int x = 0; x < w; x++) {
            const float fx = (float)x / (float)w, grain = rnd(x, y) - 0.5f;
            float r, g, b;
            if (up > top[0][x] && up > top[1][x] && up > top[2][x]) {
                float n = 0.5f;
                if (cloud) {
                    const float cx = (float)x / 3.f, cy = (float)y / 3.f;
                    const int ix = (int)cx, iy = (int)cy;
                    const float a = cx - (float)ix, d = cy - (float)iy, *q = cloud + iy * sw + ix;
                    n = (q[0] * (1 - a) + q[1] * a) * (1 - d) + (q[sw] * (1 - a) + q[sw + 1] * a) * d;
                }
                const float dx = ((float)x - peak_x) / (float)h, dy = ((float)y - peak_y - 0.10f * (float)h) / (float)h;
                const float glow = expf(-(dx * dx * 2.6f + dy * dy * 5.0f)), body = smooth(0.30f, 0.74f, n);
                const float lit = glow * (0.30f + 1.15f * body);
                r = 13 + 16 * body + 178 * lit, g = 12 + 13 * body + 62 * lit, b = 15 + 15 * body + 24 * lit;
                r += 70 * glow * glow * body, g += 44 * glow * glow * body;
            } else {
                /* the nearest ridge in front: darker, and the light from behind on its edge */
                const int k = up <= top[2][x] ? 2 : up <= top[1][x] ? 1 : 0;
                const float depth = top[k][x] - up;
                /* gullies that run down from the peak, lit on the side that faces the glow */
                const float fall = ((float)x - peak_x) / (depth + 0.55f * (float)h), gx = k == 0 ? fall * 5.2f : (float)x * 0.0045f;
                const float warp = 0.35f * fbm((float)x * 0.006f, (float)y * 0.006f, 3);
                const float gy = up * (k == 0 ? 0.0032f : 0.0060f);
                const float here = crags(gx + warp + (float)k * 9.f, gy + warp, 5), next = crags(gx + warp + (float)k * 9.f + 0.035f, gy + warp + 0.02f, 5);
                const float rock = clampf(0.42f + (here - next) * 2.4f + here * 0.35f, 0, 1);
                const float near_peak = expf(-powf(((float)x - peak_x) / (0.30f * (float)w), 2));
                const float rim = expf(-depth / 5.f) * (k == 0 ? 0.35f + near_peak : 0.30f * near_peak);
                const float mist = (k == 0 ? 0.55f : k == 1 ? 0.24f : 0.0f) * smooth(0.f, 0.62f * (float)h, depth) * (0.25f + 0.75f * near_peak);
                const float base = k == 0 ? 15.f : k == 1 ? 10.f : 7.f, cut = 3.2f * rock * rock * rock * (k == 0 ? 0.6f + near_peak : 0.55f);
                r = base + 24 * cut + 120 * rim + 66 * mist, g = base * 0.88f + 14 * cut + 52 * rim + 21 * mist;
                b = base * 0.88f + 10 * cut + 20 * rim + 13 * mist;
            }
            /* the menu's side dark, and the corners */
            const float side = 0.30f + 0.70f * smooth(0.12f, 0.62f, fx), vig = 1.f - 0.45f * powf(fabsf(fy - 0.45f) * 1.7f, 3.f);
            const float m = side * vig;
            c->px[y * c->stride + x] = pack(r * m + 1.6f * grain + 1, g * m + 1.6f * grain + 1, b * m + 1.6f * grain + 1);
        }
    }
    free(cloud);
    /* the edge of the mountains without its stairs */
    for (int x = 1; x + 1 < w; x++) {
        float at[3];
        for (int i = 0; i < 3; i++) at[i] = fmaxf(top[0][x - 1 + i], fmaxf(top[1][x - 1 + i], top[2][x - 1 + i]));
        const int y0 = h - (int)fmaxf(at[0], fmaxf(at[1], at[2])) - 1, y1 = h - (int)fminf(at[0], fminf(at[1], at[2])) + 1;
        for (int y = y0 < 1 ? 1 : y0; y <= y1 && y + 1 < h; y++) {
            uint32_t *d = &c->px[y * c->stride + x], rb = 0, g = 0;
            for (int i = -1; i <= 1; i++) { /* 1 2 1 across: what is above and below is alike on so steep a side */
                const uint32_t v = d[i], f = i ? 1 : 2;
                rb += (v & 0xff00ffu) * f, g += (v & 0x00ff00u) * f;
            }
            *d = 0xff000000u | ((rb >> 2) & 0xff00ffu) | ((g >> 2) & 0x00ff00u);
        }
    }
    acropolis(c, peak_x, peak_y, (float)h / 1080.f);
    for (int k = 0; k < 3; k++) free(top[k]);
}

void ui_embers_step(UiEmber *e, int count, int w, int h, float s) {
    for (int i = 0; i < count; i++) {
        UiEmber *p = &e[i];
        if (p->size <= 0 || p->y < -10 || p->heat <= 0) {
            const int fresh = p->size <= 0;
            p->x = (float)w * (0.34f + 0.70f * (float)rand() / (float)RAND_MAX);
            p->y = fresh ? (float)h * (float)rand() / (float)RAND_MAX : (float)h + 8;
            p->vx = -14.f + 28.f * (float)rand() / (float)RAND_MAX;
            p->vy = -(34.f + 74.f * (float)rand() / (float)RAND_MAX);
            p->size = 1.2f + 2.4f * powf((float)rand() / (float)RAND_MAX, 3);
            p->heat = 0.55f + 0.45f * (float)rand() / (float)RAND_MAX;
        }
        p->vx += (noise(p->x * 0.006f, p->y * 0.006f) - 0.47f) * 60.f * s;
        p->x += p->vx * s, p->y += p->vy * s;
        p->heat -= 0.055f * s;
    }
}
void ui_embers_draw(UiCanvas *c, const UiEmber *e, int count) {
    for (int i = 0; i < count; i++) {
        const float rad = e[i].size * 3.2f, heat = clampf(e[i].heat, 0, 1);
        const int x0 = (int)(e[i].x - rad), x1 = (int)(e[i].x + rad) + 1, y0 = (int)(e[i].y - rad), y1 = (int)(e[i].y + rad) + 1;
        for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < c->h; y++)
            for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < c->w; x++) {
                const float dx = (float)x - e[i].x, dy = (float)y - e[i].y, q = (dx * dx + dy * dy) / (e[i].size * e[i].size);
                const float l = heat * (1.f / (1.f + q * q * 1.4f)) * (1.f - clampf((dx * dx + dy * dy) / (rad * rad), 0, 1));
                uint32_t *d = &c->px[y * c->stride + x];
                *d = pack((float)(*d & 255) + 255 * l, (float)((*d >> 8) & 255) + 138 * l * heat, (float)((*d >> 16) & 255) + 46 * l * heat);
            }
    }
}

void ui_compose(UiCanvas *out, const UiCanvas *layer, int y0, int y1) {
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < out->h; y++) {
        uint32_t *d = out->px + y * out->stride;
        const uint32_t *s = layer->px + y * layer->stride;
        for (int x = 0; x < out->w; x++) {
            const uint32_t v = s[x], ia = 256 - (v >> 24) - (v >> 31);
            if (!v) continue;
            const uint32_t rb = (((d[x] & 0xff00ffu) * ia) >> 8) & 0xff00ffu, g = (((d[x] & 0x00ff00u) * ia) >> 8) & 0x00ff00u;
            d[x] = 0xff000000u | ((v & 0xffffffu) + rb + g);
        }
    }
}
