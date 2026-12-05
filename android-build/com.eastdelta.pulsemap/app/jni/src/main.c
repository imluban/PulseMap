#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>

#define W 420
#define H 900
#define MAX_REPORTS 100
#define REPORT_FILE "reports.dat"
#define PROFILE_FILE "profile.dat"
#define SOCIAL_FILE "social.dat"
#define MAX_COMMENTS 6
#define CACHE_SIZE 384

#define RED_R 105
#define RED_G 29
#define RED_B 55
#define BG_R 247
#define BG_G 245
#define BG_B 240
#define INK_R 39
#define INK_G 35
#define INK_B 39
#define MUTED_R 133
#define MUTED_G 124
#define MUTED_B 125
#define GOLD_R 190
#define GOLD_G 157
#define GOLD_B 111

typedef enum {
    SCREEN_DASHBOARD,
    SCREEN_REPORT,
    SCREEN_INCIDENTS,
    SCREEN_DETAIL,
    SCREEN_CONFIRMATION,
    SCREEN_ADMIN,
    SCREEN_PROFILE,
    SCREEN_COMMENTS
} AppScreen;

typedef enum {
    FIELD_NONE = -1,
    FIELD_TITLE,
    FIELD_LOCATION,
    FIELD_DESCRIPTION,
    FIELD_SEARCH,
    FIELD_NAME,
    FIELD_DEPARTMENT,
    FIELD_BIO,
    FIELD_COMMENT
} ActiveField;

typedef struct {
    char title[96];
    char location[96];
    char description[256];
    int category;
    int severity;
    int status;
    int confirmations;
} ReportRecord;

typedef struct {
    char title[96];
    char location[96];
    char description[256];
    int category;
    int severity;
    int status;
} PreviousReportRecord;

typedef struct {
    char title[96];
    char location[96];
    char description[256];
    int category;
    int severity;
} LegacyReportRecord;

typedef struct {
    int likes;
    int dislikes;
    int reaction; /* -1 = dislike, 0 = neutral, 1 = like */
    int comment_count;
    char comments[MAX_COMMENTS][160];
} SocialRecord;

typedef struct {
    char text[512];
    Uint8 r, g, b;
    int size;
    SDL_Texture *texture;
    int width, height;
    uint32_t used;
} TextCacheEntry;

static ReportRecord reports[MAX_REPORTS];
static size_t report_count = 0;
static SocialRecord social[MAX_REPORTS];
static char comment_draft[160] = "";
static size_t caret_position = 0; /* UTF-8 byte offset in the active field */

static bool has_non_whitespace(const char *value);

static char title[96] = "";
static char location[96] = "";
static char description[256] = "";
static char search_query[96] = "";
static char error_message[100] = "";

static char profile_name[64] = "Campus Member";
static char profile_department[80] = "East Delta University";
static char profile_bio[160] = "Here to make our campus better.";

static const char *categories[] = {
    "Facilities", "Cleanliness", "Safety", "Internet", "Other"
};

static const char *severities[] = {
    "Low", "Medium", "High", "Critical"
};

static int category = 0;
static int severity = 1;

static float ui_scale = 1.0f;
static TTF_Font *font = NULL;
static TextCacheEntry cache[CACHE_SIZE];
static uint32_t cache_clock = 0;

/* Keep a consistent Android status-bar breathing area on every screen.
   Existing UI coordinates are compressed gently into the safe content area. */
#define SAFE_TOP 34.0f
#define SAFE_BOTTOM 18.0f
static const float SAFE_Y_SCALE = (900.0f - SAFE_TOP - SAFE_BOTTOM) / 900.0f;
static float map_y(float y) { return SAFE_TOP + y * SAFE_Y_SCALE; }
static float map_h(float h) { return h * SAFE_Y_SCALE; }
static float unmap_y(float y) { return (y - SAFE_TOP) / SAFE_Y_SCALE; }

/* =========================================================
   TEXT ENGINE
   ========================================================= */

static void clear_text_cache(void)
{
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (cache[i].texture) {
            SDL_DestroyTexture(cache[i].texture);
            cache[i].texture = NULL;
        }

        cache[i].text[0] = '\0';
        cache[i].used = 0;
    }
}

static bool initialize_text_engine(void)
{
    if (!TTF_Init()) {
        SDL_Log("TTF initialization failed: %s", SDL_GetError());
        return false;
    }

    font = TTF_OpenFont("fonts/Roboto.ttf", 14.0f);

    if (!font) {
        SDL_Log("Could not load Roboto: %s", SDL_GetError());
        TTF_Quit();
        return false;
    }

    TTF_SetFontHinting(font, TTF_HINTING_NORMAL);
    return true;
}

static void shutdown_text_engine(void)
{
    clear_text_cache();

    if (font) {
        TTF_CloseFont(font);
        font = NULL;
    }

    TTF_Quit();
}

static TextCacheEntry *get_text_texture(
    SDL_Renderer *renderer,
    const char *text,
    Uint8 r, Uint8 g, Uint8 b,
    int size)
{
    if (!font || !text || !text[0]) return NULL;

    if (size < 9) size = 9;
    if (size > 100) size = 100;

    for (int i = 0; i < CACHE_SIZE; i++) {
        TextCacheEntry *e = &cache[i];

        if (e->texture &&
            e->size == size &&
            e->r == r && e->g == g && e->b == b &&
            strcmp(e->text, text) == 0) {
            e->used = ++cache_clock;
            return e;
        }
    }

    int target = 0;
    uint32_t oldest = UINT32_MAX;

    for (int i = 0; i < CACHE_SIZE; i++) {
        if (!cache[i].texture) {
            target = i;
            break;
        }

        if (cache[i].used < oldest) {
            oldest = cache[i].used;
            target = i;
        }
    }

    TextCacheEntry *e = &cache[target];

    if (e->texture) {
        SDL_DestroyTexture(e->texture);
        e->texture = NULL;
    }

    TTF_SetFontSize(font, (float)size);

    SDL_Color color = {r, g, b, 255};
    SDL_Surface *surface =
        TTF_RenderText_Blended(font, text, 0, color);

    if (!surface) return NULL;

    SDL_Texture *texture =
        SDL_CreateTextureFromSurface(renderer, surface);

    if (!texture) {
        SDL_DestroySurface(surface);
        return NULL;
    }

    e->texture = texture;
    e->width = surface->w;
    e->height = surface->h;
    e->size = size;
    e->r = r;
    e->g = g;
    e->b = b;
    e->used = ++cache_clock;

    snprintf(e->text, sizeof(e->text), "%s", text);

    SDL_DestroySurface(surface);
    return e;
}

static void draw_text_sized(
    SDL_Renderer *renderer,
    float sx, float sy,
    float x, float y,
    const char *text,
    Uint8 r, Uint8 g, Uint8 b, int base_size)
{
    if (!font || !text || !text[0]) return;

    char fitted[512];
    snprintf(fitted, sizeof(fitted), "%s", text);

    float scale = ui_scale;
    if (scale < 1.0f) scale = 1.0f;

    float max_width = W - x - 14;
    if (max_width < 5) return;

    if (base_size < 9) base_size = 9;
    if (base_size > 34) base_size = 34;
    int chosen = base_size;
    int mw = 0, mh = 0;

    for (int size = base_size; size >= 9; size--) {
        TTF_SetFontSize(font, size * scale);

        if (TTF_GetStringSize(font, fitted, 0, &mw, &mh) &&
            mw / scale <= max_width) {
            chosen = size;
            break;
        }
    }

    TTF_SetFontSize(font, chosen * scale);

    if (!TTF_GetStringSize(font, fitted, 0, &mw, &mh))
        return;

    while (mw / scale > max_width) {
        size_t len = strlen(fitted);
        if (!len) return;

        do {
            len--;
        } while (len > 0 &&
                 ((unsigned char)fitted[len] & 0xC0) == 0x80);

        fitted[len] = '\0';

        if (strlen(fitted) + 3 < sizeof(fitted))
            strcat(fitted, "...");

        if (!TTF_GetStringSize(font, fitted, 0, &mw, &mh))
            return;
    }

    TextCacheEntry *e = get_text_texture(
        renderer, fitted, r, g, b,
        (int)(chosen * scale + 0.5f)
    );

    if (!e || !e->texture) return;

    SDL_FRect dst = {
        x * sx,
        map_y(y) * sy,
        e->width * sx / scale,
        e->height * sy * SAFE_Y_SCALE / scale
    };

    SDL_RenderTexture(renderer, e->texture, NULL, &dst);
}

static void draw_text(SDL_Renderer *renderer, float sx, float sy,
                      float x, float y, const char *text,
                      Uint8 r, Uint8 g, Uint8 b)
{
    draw_text_sized(renderer, sx, sy, x, y, text, r, g, b, 14);
}

/* Draw text around its true visual centre, not an estimated baseline.
   Use this for labels sitting inside buttons, chips and navigation pills. */
static void draw_text_centered(SDL_Renderer *renderer,
                               float sx, float sy,
                               float center_x, float center_y,
                               const char *text,
                               Uint8 r, Uint8 g, Uint8 b,
                               int base_size)
{
    if (!font || !text || !text[0]) return;

    float scale = ui_scale;
    if (scale < 1.0f) scale = 1.0f;

    int size = base_size;
    if (size < 9) size = 9;
    if (size > 34) size = 34;

    TTF_SetFontSize(font, (float)(size * scale));
    TextCacheEntry *entry = get_text_texture(
        renderer, text, r, g, b, (int)(size * scale + 0.5f));
    if (!entry || !entry->texture) return;

    SDL_FRect dst = {
        (center_x - entry->width / (2.0f * scale)) * sx,
        (map_y(center_y) - entry->height * SAFE_Y_SCALE / (2.0f * scale)) * sy,
        entry->width * sx / scale,
        entry->height * sy * SAFE_Y_SCALE / scale
    };
    SDL_RenderTexture(renderer, entry->texture, NULL, &dst);
}

static void centered_label(SDL_Renderer *r, float sx, float sy,
                           float cx, float cy, const char *text,
                           Uint8 red, Uint8 green, Uint8 blue)
{
    draw_text_centered(r, sx, sy, cx, cy, text,
                       red, green, blue, 14);
}

/* =========================================================
   DRAWING HELPERS
   ========================================================= */

static void color(SDL_Renderer *r, Uint8 red, Uint8 green, Uint8 blue)
{
    SDL_SetRenderDrawColor(r, red, green, blue, 255);
}

static void rect(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w, float h,
                 Uint8 red, Uint8 green, Uint8 blue)
{
    SDL_FRect f = {x * sx, map_y(y) * sy, w * sx, map_h(h) * sy};
    color(r, red, green, blue);
    SDL_RenderFillRect(r, &f);
}

static void rounded(SDL_Renderer *r, float sx, float sy,
                    float x, float y, float w, float h,
                    float radius,
                    Uint8 red, Uint8 green, Uint8 blue)
{
    color(r, red, green, blue);

    if (radius < 1) {
        SDL_FRect f = {x * sx, map_y(y) * sy, w * sx, map_h(h) * sy};
        SDL_RenderFillRect(r, &f);
        return;
    }

    if (radius > h / 2) radius = h / 2;
    if (radius > w / 2) radius = w / 2;

    for (int row = 0; row < (int)h; row++) {
        float inset = 0;

        if (row < radius) {
            float dy = radius - row;
            inset = radius - sqrtf(radius * radius - dy * dy);
        } else if (row >= h - radius) {
            float dy = row - (h - radius - 1);
            inset = radius - sqrtf(radius * radius - dy * dy);
        }

        SDL_FRect f = {
            (x + inset) * sx,
            (map_y(y) + row * SAFE_Y_SCALE) * sy,
            (w - inset * 2) * sx,
            sy * SAFE_Y_SCALE + 0.5f
        };

        SDL_RenderFillRect(r, &f);
    }
}

static void label(SDL_Renderer *r, float sx, float sy,
                  float x, float y, const char *text,
                  Uint8 red, Uint8 green, Uint8 blue)
{
    draw_text(r, sx, sy, x, y, text, red, green, blue);
}

static void label_size(SDL_Renderer *r, float sx, float sy,
                       float x, float y, const char *text,
                       Uint8 red, Uint8 green, Uint8 blue, int size)
{
    draw_text_sized(r, sx, sy, x, y, text, red, green, blue, size);
}

static void line(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w,
                 Uint8 red, Uint8 green, Uint8 blue)
{
    rect(r, sx, sy, x, y, w, 1, red, green, blue);
}

static void background(SDL_Renderer *r, float sx, float sy)
{
    /* Paint the status-bar safe area too; content itself starts below it. */
    SDL_FRect f = {0, 0, W * sx, H * sy};
    color(r, BG_R, BG_G, BG_B);
    SDL_RenderFillRect(r, &f);
}

static void card(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w, float h)
{
    rounded(r, sx, sy, x, y + 3, w, h, 19, 231, 226, 219);
    rounded(r, sx, sy, x, y, w, h, 19, 255, 254, 251);
}

static void button(SDL_Renderer *r, float sx, float sy,
                   float x, float y, float w, float h,
                   const char *text, bool primary)
{
    if (primary) {
        rounded(r, sx, sy, x, y + 2, w, h, 15, 77, 19, 39);
        rounded(r, sx, sy, x, y, w, h, 15,
                RED_R, RED_G, RED_B);
        draw_text_centered(r, sx, sy, x + w / 2, y + h / 2,
                           text, 255, 252, 249, 15);
    } else {
        rounded(r, sx, sy, x, y, w, h, 15, 246, 239, 232);
        draw_text_centered(r, sx, sy, x + w / 2, y + h / 2,
                           text, RED_R, RED_G, RED_B, 14);
    }
}

static void header(SDL_Renderer *r, float sx, float sy,
                   const char *heading, const char *subheading,
                   bool show_brand)
{
    rect(r, sx, sy, 0, 0, W, 155, BG_R, BG_G, BG_B);

    if (show_brand) {
        rounded(r, sx, sy, 20, 26, 72, 28, 9,
                239, 229, 220);
        label(r, sx, sy, 31, 34, "PULSEMAP", RED_R, RED_G, RED_B);
    }

    label(r, sx, sy, 22, show_brand ? 73 : 34,
          "‹  BACK", MUTED_R, MUTED_G, MUTED_B);
    label_size(r, sx, sy, 22, show_brand ? 99 : 69,
               heading, INK_R, INK_G, INK_B, 23);
    label(r, sx, sy, 23, show_brand ? 132 : 105,
          subheading, MUTED_R, MUTED_G, MUTED_B);
    line(r, sx, sy, 20, 154, 380, 230, 222, 212);
}

static void draw_text_cursor(SDL_Renderer *r, float sx, float sy,
                             float x, float y, const char *value)
{
    if (!font || !value || ((SDL_GetTicks() / 500) % 2) != 0) return;

    float scale = ui_scale;
    if (scale < 1.0f) scale = 1.0f;
    TTF_SetFontSize(font, 14.0f * scale);

    size_t len = strlen(value);
    size_t pos = caret_position > len ? len : caret_position;
    char prefix[512];
    if (pos >= sizeof(prefix)) pos = sizeof(prefix) - 1;
    memcpy(prefix, value, pos);
    prefix[pos] = '\0';

    int text_w = 0, text_h = 0;
    if (!TTF_GetStringSize(font, prefix, 0, &text_w, &text_h)) return;

    float cursor_x = x + (float)text_w / scale + 2.0f;
    if (cursor_x > 393.0f) cursor_x = 393.0f;

    SDL_FRect caret = {
        cursor_x * sx,
        map_y(y + 1.0f) * sy,
        2.0f * sx,
        20.0f * sy * SAFE_Y_SCALE
    };
    color(r, RED_R, RED_G, RED_B);
    SDL_RenderFillRect(r, &caret);
}

static void field(SDL_Renderer *r, float sx, float sy,
                  float y, float h, const char *heading,
                  const char *value, bool active)
{
    label(r, sx, sy, 25, y - 20, heading,
          MUTED_R, MUTED_G, MUTED_B);
    rounded(r, sx, sy, 20, y, 380, h, 14,
            active ? 255 : 250,
            active ? 252 : 248,
            active ? 249 : 244);
    rounded(r, sx, sy, 20, y, 380, 1, 1,
            active ? RED_R : 231,
            active ? RED_G : 225,
            active ? RED_B : 219);
    label(r, sx, sy, 35, y + 13,
          value[0] ? value : "Tap to enter",
          value[0] ? INK_R : 164,
          value[0] ? INK_G : 153,
          value[0] ? INK_B : 155);
    if (active) {
        rounded(r, sx, sy, 20, y, 3, h, 2,
                RED_R, RED_G, RED_B);
        draw_text_cursor(r, sx, sy, 35, y + 13, value);
    }
}

static void done_button(SDL_Renderer *r, float sx, float sy)
{
    rounded(r, sx, sy, 325, 35, 75, 45, 13,
            239, 229, 220);
    centered_label(r, sx, sy, 362.5f, 57.5f, "DONE",
                   RED_R, RED_G, RED_B);
}

/* =========================================================
   PROFILE AND STORAGE
   ========================================================= */

static void load_profile(void)
{
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return;

    char path[1024];
    snprintf(path, sizeof(path), "%s%s", dir, PROFILE_FILE);

    FILE *f = fopen(path, "rb");

    if (f) {
        char values[3][160] = {{0}};

        if (fread(values, sizeof(values), 1, f) == 1) {
            values[0][159] = '\0';
            values[1][159] = '\0';
            values[2][159] = '\0';

            snprintf(profile_name, sizeof(profile_name), "%s", values[0]);
            snprintf(profile_department, sizeof(profile_department), "%s", values[1]);
            snprintf(profile_bio, sizeof(profile_bio), "%s", values[2]);
        }

        fclose(f);
    }

    SDL_free(dir);
}

static bool save_profile(void)
{
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return false;

    char path[1024], temp[1060];

    snprintf(path, sizeof(path), "%s%s", dir, PROFILE_FILE);
    snprintf(temp, sizeof(temp), "%s.tmp", path);

    FILE *f = fopen(temp, "wb");
    bool ok = false;

    if (f) {
        char values[3][160] = {{0}};

        snprintf(values[0], sizeof(values[0]), "%s", profile_name);
        snprintf(values[1], sizeof(values[1]), "%s", profile_department);
        snprintf(values[2], sizeof(values[2]), "%s", profile_bio);

        ok = fwrite(values, sizeof(values), 1, f) == 1;

        if (fclose(f) != 0) ok = false;
        if (ok && rename(temp, path) != 0) ok = false;
        if (!ok) remove(temp);
    }

    SDL_free(dir);
    return ok;
}

static bool save_reports(void)
{
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return false;

    char path[1024], temp[1060];

    snprintf(path, sizeof(path), "%s%s", dir, REPORT_FILE);
    snprintf(temp, sizeof(temp), "%s.tmp", path);

    FILE *f = fopen(temp, "wb");
    bool ok = false;

    if (f) {
        uint32_t count = (uint32_t)report_count;

        ok = fwrite(&count, sizeof(count), 1, f) == 1 &&
             (count == 0 ||
              fwrite(reports, sizeof(ReportRecord), count, f) == count);

        if (fflush(f) != 0) ok = false;
        if (fclose(f) != 0) ok = false;
        if (ok && rename(temp, path) != 0) ok = false;
        if (!ok) remove(temp);
    }

    SDL_free(dir);
    return ok;
}

static bool save_social(void)
{
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return false;
    char path[1024], temp[1060];
    snprintf(path, sizeof(path), "%s%s", dir, SOCIAL_FILE);
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    FILE *f = fopen(temp, "wb");
    bool ok = false;
    if (f) {
        uint32_t count = (uint32_t)report_count;
        ok = fwrite(&count, sizeof(count), 1, f) == 1 &&
             (count == 0 || fwrite(social, sizeof(SocialRecord), count, f) == count);
        if (fclose(f) != 0) ok = false;
        if (ok && rename(temp, path) != 0) ok = false;
        if (!ok) remove(temp);
    }
    SDL_free(dir);
    return ok;
}

static void load_social(void)
{
    memset(social, 0, sizeof(social));
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof(path), "%s%s", dir, SOCIAL_FILE);
    FILE *f = fopen(path, "rb");
    if (f) {
        uint32_t count = 0;
        if (fread(&count, sizeof(count), 1, f) == 1 && count <= MAX_REPORTS) {
            size_t take = count < report_count ? count : report_count;
            if (take) fread(social, sizeof(SocialRecord), take, f);
            for (size_t i = 0; i < take; i++) {
                if (social[i].likes < 0) social[i].likes = 0;
                if (social[i].dislikes < 0) social[i].dislikes = 0;
                if (social[i].reaction < -1 || social[i].reaction > 1) social[i].reaction = 0;
                if (social[i].comment_count < 0) social[i].comment_count = 0;
                if (social[i].comment_count > MAX_COMMENTS) social[i].comment_count = MAX_COMMENTS;
                for (int j = 0; j < MAX_COMMENTS; j++) social[i].comments[j][159] = '\0';
            }
        }
        fclose(f);
    }
    SDL_free(dir);
}

static void add_reaction(size_t index, int reaction)
{
    if (index >= report_count || (reaction != 1 && reaction != -1)) return;
    SocialRecord old = social[index];
    int old_confirmations = reports[index].confirmations;
    if (social[index].reaction == reaction) {
        if (reaction == 1 && social[index].likes > 0) social[index].likes--;
        if (reaction == -1 && social[index].dislikes > 0) social[index].dislikes--;
        social[index].reaction = 0;
    } else {
        if (social[index].reaction == 1 && social[index].likes > 0) social[index].likes--;
        if (social[index].reaction == -1 && social[index].dislikes > 0) social[index].dislikes--;
        if (reaction == 1) social[index].likes++;
        else social[index].dislikes++;
        social[index].reaction = reaction;
    }

    /* A Like confirms that the issue is real. Dislike does not.
       Removing or changing a Like removes that user's confirmation. */
    if (old.reaction != 1 && social[index].reaction == 1) {
        if (reports[index].confirmations < 999999)
            reports[index].confirmations++;
    } else if (old.reaction == 1 && social[index].reaction != 1) {
        if (reports[index].confirmations > 0)
            reports[index].confirmations--;
    }

    if (!save_social() || !save_reports()) {
        social[index] = old;
        reports[index].confirmations = old_confirmations;
        save_social();
        save_reports();
    }
}

static bool add_comment(size_t index)
{
    if (index >= report_count || !has_non_whitespace(comment_draft)) return false;
    SocialRecord old = social[index];
    if (social[index].comment_count >= MAX_COMMENTS) {
        memmove(&social[index].comments[0], &social[index].comments[1],
                (MAX_COMMENTS - 1) * sizeof(social[index].comments[0]));
        social[index].comment_count = MAX_COMMENTS - 1;
    }
    snprintf(social[index].comments[social[index].comment_count], 160, "%s", comment_draft);
    social[index].comment_count++;
    if (!save_social()) {
        social[index] = old;
        return false;
    }
    comment_draft[0] = '\0';
    return true;
}

static void load_reports(void)
{
    char *dir = SDL_GetPrefPath("EastDelta", "PulseMap");
    if (!dir) return;

    char path[1024];
    snprintf(path, sizeof(path), "%s%s", dir, REPORT_FILE);

    FILE *f = fopen(path, "rb");
    if (!f) {
        SDL_free(dir);
        return;
    }

    uint32_t count = 0;
    report_count = 0;

    if (fread(&count, sizeof(count), 1, f) == 1 &&
        count <= MAX_REPORTS) {

        fseek(f, 0, SEEK_END);
        long file_size = ftell(f);
        long start = sizeof(count);

        long current_size = start +
            (long)count * sizeof(ReportRecord);

        long previous_size = start +
            (long)count * sizeof(PreviousReportRecord);

        long legacy_size = start +
            (long)count * sizeof(LegacyReportRecord);

        if (file_size == current_size &&
            fseek(f, start, SEEK_SET) == 0) {

            if (count == 0 ||
                fread(reports, sizeof(ReportRecord), count, f) == count) {
                report_count = count;

                for (size_t i = 0; i < report_count; i++) {
                    reports[i].title[95] = '\0';
                    reports[i].location[95] = '\0';
                    reports[i].description[255] = '\0';

                    if (reports[i].category < 0 ||
                        reports[i].category > 4)
                        reports[i].category = 4;

                    if (reports[i].severity < 0 ||
                        reports[i].severity > 3)
                        reports[i].severity = 1;

                    if (reports[i].status < 0 ||
                        reports[i].status > 2)
                        reports[i].status = 0;

                    if (reports[i].confirmations < 0)
                        reports[i].confirmations = 0;
                }
            }

        } else if (file_size == previous_size &&
                   fseek(f, start, SEEK_SET) == 0) {

            for (uint32_t i = 0; i < count; i++) {
                PreviousReportRecord old;

                if (fread(&old, sizeof(old), 1, f) != 1)
                    break;

                memset(&reports[i], 0, sizeof(reports[i]));

                memcpy(reports[i].title, old.title, sizeof(old.title));
                memcpy(reports[i].location, old.location, sizeof(old.location));
                memcpy(reports[i].description,
                       old.description, sizeof(old.description));

                reports[i].title[95] = '\0';
                reports[i].location[95] = '\0';
                reports[i].description[255] = '\0';

                reports[i].category = old.category;
                reports[i].severity = old.severity;
                reports[i].status = old.status;
                reports[i].confirmations = 0;

                report_count++;
            }

            if (report_count != count) report_count = 0;
            else save_reports();

        } else if (file_size == legacy_size &&
                   fseek(f, start, SEEK_SET) == 0) {

            for (uint32_t i = 0; i < count; i++) {
                LegacyReportRecord old;

                if (fread(&old, sizeof(old), 1, f) != 1)
                    break;

                memset(&reports[i], 0, sizeof(reports[i]));

                memcpy(reports[i].title, old.title, sizeof(old.title));
                memcpy(reports[i].location, old.location, sizeof(old.location));
                memcpy(reports[i].description,
                       old.description, sizeof(old.description));

                reports[i].title[95] = '\0';
                reports[i].location[95] = '\0';
                reports[i].description[255] = '\0';

                reports[i].category = old.category;
                reports[i].severity = old.severity;
                reports[i].status = 0;
                reports[i].confirmations = 0;

                report_count++;
            }

            if (report_count != count) report_count = 0;
            else save_reports();
        }
    }

    fclose(f);
    SDL_free(dir);
}

/* =========================================================
   INPUT
   ========================================================= */

static char *active_buffer(ActiveField f)
{
    switch (f) {
        case FIELD_TITLE: return title;
        case FIELD_LOCATION: return location;
        case FIELD_DESCRIPTION: return description;
        case FIELD_SEARCH: return search_query;
        case FIELD_NAME: return profile_name;
        case FIELD_DEPARTMENT: return profile_department;
        case FIELD_BIO: return profile_bio;
        case FIELD_COMMENT: return comment_draft;
        default: return NULL;
    }
}

static size_t active_capacity(ActiveField f)
{
    switch (f) {
        case FIELD_TITLE: return sizeof(title);
        case FIELD_LOCATION: return sizeof(location);
        case FIELD_DESCRIPTION: return sizeof(description);
        case FIELD_SEARCH: return sizeof(search_query);
        case FIELD_NAME: return sizeof(profile_name);
        case FIELD_DEPARTMENT: return sizeof(profile_department);
        case FIELD_BIO: return sizeof(profile_bio);
        case FIELD_COMMENT: return sizeof(comment_draft);
        default: return 0;
    }
}

static size_t utf8_next(const char *s, size_t pos)
{
    size_t len = strlen(s);
    if (pos >= len) return len;
    pos++;
    while (pos < len && ((unsigned char)s[pos] & 0xC0) == 0x80) pos++;
    return pos;
}

static size_t utf8_prev(const char *s, size_t pos)
{
    if (pos == 0) return 0;
    pos--;
    while (pos > 0 && ((unsigned char)s[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

static void process_text_input(ActiveField f, const char *input)
{
    char *buffer = active_buffer(f);
    size_t cap = active_capacity(f);
    if (!buffer || !input || cap < 2) return;

    size_t len = strlen(buffer);
    if (caret_position > len) caret_position = len;
    size_t incoming = strlen(input);
    if (incoming == 0 || len + incoming >= cap) return;

    memmove(buffer + caret_position + incoming,
            buffer + caret_position, len - caret_position + 1);
    memcpy(buffer + caret_position, input, incoming);
    caret_position += incoming;
}

static void erase_before_caret(char *buffer)
{
    size_t len = strlen(buffer);
    if (caret_position > len) caret_position = len;
    if (!caret_position) return;
    size_t previous = utf8_prev(buffer, caret_position);
    memmove(buffer + previous, buffer + caret_position, len - caret_position + 1);
    caret_position = previous;
}

static void erase_at_caret(char *buffer)
{
    size_t len = strlen(buffer);
    if (caret_position >= len) return;
    size_t next = utf8_next(buffer, caret_position);
    memmove(buffer + caret_position, buffer + next, len - next + 1);
}

static void move_caret(ActiveField f, int direction)
{
    char *buffer = active_buffer(f);
    if (!buffer) return;
    size_t len = strlen(buffer);
    if (caret_position > len) caret_position = len;
    caret_position = direction < 0
        ? utf8_prev(buffer, caret_position)
        : utf8_next(buffer, caret_position);
}

static void place_caret_from_x(ActiveField f, float touch_x, float text_x)
{
    char *buffer = active_buffer(f);
    if (!buffer || !font) return;
    float scale = ui_scale < 1.0f ? 1.0f : ui_scale;
    TTF_SetFontSize(font, 14.0f * scale);
    float target = (touch_x - text_x) * scale;
    if (target <= 0) { caret_position = 0; return; }

    size_t len = strlen(buffer), pos = 0;
    float best = 0.0f;
    while (pos < len) {
        size_t next = utf8_next(buffer, pos);
        char prefix[512];
        size_t n = next < sizeof(prefix) ? next : sizeof(prefix) - 1;
        memcpy(prefix, buffer, n);
        prefix[n] = '\0';
        int width = 0, height = 0;
        if (!TTF_GetStringSize(font, prefix, 0, &width, &height)) break;
        if ((float)width >= target) {
            int previous_width = (int)best;
            caret_position = (target - previous_width < (float)width - target) ? pos : next;
            return;
        }
        best = (float)width;
        pos = next;
    }
    caret_position = len;
}

static void stop_text_input(SDL_Window *window, ActiveField *active)
{
    if (*active != FIELD_NONE) {
        SDL_StopTextInput(window);
        SDL_ClearComposition(window);
    }

    *active = FIELD_NONE;
}

static void activate_field(SDL_Window *window,
                           ActiveField *active,
                           ActiveField next)
{
    if (next == FIELD_NONE) return;

    /*
       Important: tapping the currently active field
       must reopen the Android keyboard if it was hidden.
    */
    if (*active == next) {
        SDL_StartTextInput(window);
        return;
    }

    if (*active != FIELD_NONE) {
        SDL_StopTextInput(window);
        SDL_ClearComposition(window);
    }

    *active = next;
    char *buffer = active_buffer(next);
    caret_position = buffer ? strlen(buffer) : 0;
    SDL_StartTextInput(window);
}

static bool has_non_whitespace(const char *value)
{
    while (*value) {
        if (!isspace((unsigned char)*value)) return true;
        value++;
    }

    return false;
}

static bool handle_back(SDL_Window *window,
                        AppScreen *screen,
                        ActiveField *active,
                        bool *keyboard,
                        bool *profile_editing)
{
    /*
       First Back: dismiss keyboard, but remain in edit mode.
    */
    if (*active != FIELD_NONE) {
        stop_text_input(window, active);
        *keyboard = false;
        return true;
    }

    /*
       Second Back while editing: leave edit mode,
       return to the normal profile page.
    */
    if (*screen == SCREEN_PROFILE && *profile_editing) {
        save_profile();
        *profile_editing = false;
        *keyboard = false;
        return true;
    }

    if (*screen == SCREEN_COMMENTS) {
        *screen = SCREEN_INCIDENTS;
        *keyboard = false;
        return true;
    }

    if (*screen != SCREEN_DASHBOARD) {
        *screen = SCREEN_DASHBOARD;
        *keyboard = false;
        return true;
    }

    return false;
}

/* =========================================================
   REPORT FUNCTIONS
   ========================================================= */

static void clear_report(void)
{
    title[0] = '\0';
    location[0] = '\0';
    description[0] = '\0';
    category = 0;
    severity = 1;
    error_message[0] = '\0';
}

static bool submit_report(AppScreen *screen)
{
    ReportRecord record;
    ReportRecord oldest;
    SocialRecord oldest_social;
    bool full = report_count >= MAX_REPORTS;

    if (!has_non_whitespace(title)) {
        snprintf(error_message, sizeof(error_message),
                 "PLEASE ENTER A TITLE");
        return false;
    }

    if (!has_non_whitespace(location)) {
        snprintf(error_message, sizeof(error_message),
                 "PLEASE ENTER A LOCATION");
        return false;
    }

    if (!has_non_whitespace(description)) {
        snprintf(error_message, sizeof(error_message),
                 "PLEASE ENTER A DESCRIPTION");
        return false;
    }

    memset(&record, 0, sizeof(record));

    snprintf(record.title, sizeof(record.title), "%s", title);
    snprintf(record.location, sizeof(record.location), "%s", location);
    snprintf(record.description, sizeof(record.description), "%s", description);

    record.category = category;
    record.severity = severity;
    record.status = 0;
    record.confirmations = 0;

    if (full) {
        oldest = reports[0];
        oldest_social = social[0];

        memmove(&reports[0], &reports[1],
                (MAX_REPORTS - 1) * sizeof(ReportRecord));
        memmove(&social[0], &social[1],
                (MAX_REPORTS - 1) * sizeof(SocialRecord));

        report_count--;
    }

    reports[report_count] = record;
    memset(&social[report_count], 0, sizeof(SocialRecord));
    report_count++;

    if (!save_reports()) {
        report_count--;

        if (full) {
            memmove(&reports[1], &reports[0],
                    (MAX_REPORTS - 1) * sizeof(ReportRecord));

            reports[0] = oldest;
            memmove(&social[1], &social[0],
                    (MAX_REPORTS - 1) * sizeof(SocialRecord));
            social[0] = oldest_social;
            report_count++;
        }

        snprintf(error_message, sizeof(error_message),
                 "COULD NOT SAVE REPORT");
        return false;
    }

    save_social();
    error_message[0] = '\0';
    *screen = SCREEN_CONFIRMATION;
    return true;
}

/* =========================================================
   FILTERS AND STATISTICS
   ========================================================= */

static bool contains_text(const char *text, const char *query)
{
    if (!query || !query[0]) return true;
    if (!text) return false;

    size_t qlen = strlen(query);
    size_t tlen = strlen(text);

    if (qlen > tlen) return false;

    for (size_t i = 0; i <= tlen - qlen; i++) {
        size_t j = 0;

        while (j < qlen &&
               tolower((unsigned char)text[i + j]) ==
               tolower((unsigned char)query[j]))
            j++;

        if (j == qlen) return true;
    }

    return false;
}

static bool matches_report(const ReportRecord *item,
                           int filter, const char *query)
{
    if (filter >= 0 && item->category != filter)
        return false;

    return contains_text(item->title, query) ||
           contains_text(item->location, query) ||
           contains_text(item->description, query);
}

static size_t filtered_count(int filter, const char *query)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; i++)
        if (matches_report(&reports[i], filter, query))
            count++;

    return count;
}

static size_t filtered_index(size_t row, int filter, const char *query)
{
    size_t visible = 0;

    for (size_t i = report_count; i > 0; i--) {
        size_t index = i - 1;

        if (matches_report(&reports[index], filter, query)) {
            if (visible == row) return index;
            visible++;
        }
    }

    return (size_t)-1;
}

static size_t status_count(int status)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; i++)
        if (reports[i].status == status)
            count++;

    return count;
}

static int resolution_rate(void)
{
    if (!report_count) return 0;

    return (int)(status_count(2) * 100 / report_count);
}

static float max_incident_scroll(int filter, const char *query)
{
    /* Cards begin at 380, advance by 160, and are 146px tall.
       The clipped feed viewport is 370..810 (440px high). */
    float value = (float)filtered_count(filter, query) * 160.0f - 444.0f;
    return value > 0.0f ? value : 0.0f;
}

static const char *status_name(int status)
{
    if (status == 1) return "UNDER REVIEW";
    if (status == 2) return "RESOLVED";
    return "SUBMITTED";
}

static void severity_color(int severity,
                           Uint8 *r, Uint8 *g, Uint8 *b)
{
    switch (severity) {
        case 0: *r = 45; *g = 135; *b = 80; break;
        case 1: *r = 175; *g = 125; *b = 35; break;
        case 3: *r = 190; *g = 35; *b = 45; break;
        default: *r = RED_R; *g = RED_G; *b = RED_B; break;
    }
}

static void status_color(int status,
                         Uint8 *r, Uint8 *g, Uint8 *b)
{
    if (status == 2) {
        *r = 38; *g = 135; *b = 83;
    } else if (status == 1) {
        *r = 175; *g = 125; *b = 35;
    } else {
        *r = RED_R; *g = RED_G; *b = RED_B;
    }
}

/* =========================================================
   BOTTOM NAVIGATION
   ========================================================= */

static void bottom_nav(SDL_Renderer *r, float sx, float sy,
                       AppScreen screen)
{
    const char *names[] = {"HOME", "FEED", "REPORT", "PROFILE"};
    int active = 0;
    if (screen == SCREEN_INCIDENTS || screen == SCREEN_DETAIL) active = 1;
    else if (screen == SCREEN_REPORT) active = 2;
    else if (screen == SCREEN_PROFILE) active = 3;

    rounded(r, sx, sy, 9, 819, 402, 72, 22, 230, 224, 216);
    rounded(r, sx, sy, 9, 816, 402, 72, 22, 255, 254, 251);
    for (int i = 0; i < 4; i++) {
        float x = i * 105.0f;
        if (i == active) {
            rounded(r, sx, sy, x + 12, 827, 81, 48, 15,
                    245, 236, 230);
        }
        centered_label(r, sx, sy, x + 52.5f, 851, names[i],
                       i == active ? RED_R : 143,
                       i == active ? RED_G : 134,
                       i == active ? RED_B : 134);
    }
}

/* =========================================================
   DASHBOARD
   ========================================================= */

static void draw_dashboard(SDL_Renderer *r, float sx, float sy)
{
    char number[64];
    background(r, sx, sy);

    rect(r, sx, sy, 0, 0, 420, 210, 247, 245, 240);
    rounded(r, sx, sy, 286, -38, 165, 165, 82,
            239, 231, 219);
    rounded(r, sx, sy, 328, 18, 74, 74, 37,
            232, 218, 200);
    label_size(r, sx, sy, 24, 26, "PULSEMAP",
               RED_R, RED_G, RED_B, 17);
    label_size(r, sx, sy, 22, 62, "Your campus,", INK_R, INK_G, INK_B, 29);
    label_size(r, sx, sy, 22, 99, "in your hands.", RED_R, RED_G, RED_B, 29);
    label(r, sx, sy, 24, 151, "A BETTER CAMPUS STARTS WITH A VOICE",
          MUTED_R, MUTED_G, MUTED_B);
    rounded(r, sx, sy, 24, 184, 48, 3, 2, GOLD_R, GOLD_G, GOLD_B);

    label(r, sx, sy, 22, 229, "CAMPUS AT A GLANCE",
          INK_R, INK_G, INK_B);
    label(r, sx, sy, 22, 256, "Small actions. Visible impact.",
          MUTED_R, MUTED_G, MUTED_B);
    card(r, sx, sy, 16, 292, 388, 112);
    const char *captions[] = {"NEW", "IN REVIEW", "RESOLVED"};
    int values[] = {(int)status_count(0), (int)status_count(1),
                    (int)status_count(2)};
    for (int i = 0; i < 3; i++) {
        snprintf(number, sizeof(number), "%d", values[i]);
        float x = 43 + i * 128.0f;
        Uint8 cr, cg, cb;
        status_color(i, &cr, &cg, &cb);
        label_size(r, sx, sy, x, 314, number, cr, cg, cb, 24);
        label(r, sx, sy, x - 8, 359, captions[i],
              MUTED_R, MUTED_G, MUTED_B);
        if (i < 2) rect(r, sx, sy, x + 93, 315, 1, 55, 237, 231, 222);
    }

    rounded(r, sx, sy, 16, 421, 388, 116, 19,
            RED_R, RED_G, RED_B);
    rounded(r, sx, sy, 335, 435, 48, 48, 24, 132, 57, 79);
    label(r, sx, sy, 35, 445, "HAVE SOMETHING TO SHARE?",
          229, 197, 183);
    label_size(r, sx, sy, 35, 474, "Make your voice count.",
               255, 252, 249, 20);
    label(r, sx, sy, 35, 507, "REPORT A CAMPUS ISSUE   →",
          245, 222, 208);

    card(r, sx, sy, 16, 552, 388, 89);
    label(r, sx, sy, 32, 568, "THE CAMPUS PULSE",
          RED_R, RED_G, RED_B);
    snprintf(number, sizeof(number), "%u REPORTS SHARED",
             (unsigned)report_count);
    label(r, sx, sy, 32, 602, number, INK_R, INK_G, INK_B);
    snprintf(number, sizeof(number), "%d%% RESOLVED", resolution_rate());
    label(r, sx, sy, 245, 602, number, 43, 130, 83);

    card(r, sx, sy, 16, 656, 388, 88);
    label(r, sx, sy, 32, 675, "EXPLORE THE COMMUNITY",
          INK_R, INK_G, INK_B);
    label(r, sx, sy, 32, 709, "See the issues shaping campus life   →",
          MUTED_R, MUTED_G, MUTED_B);
    rounded(r, sx, sy, 16, 765, 388, 38, 12,
            239, 232, 221);
    label(r, sx, sy, 35, 778, "LOCAL ADMIN DEMO  ·  NOT AUTHENTICATED",
          RED_R, RED_G, RED_B);
}

/* =========================================================
   REPORT SCREEN
   ========================================================= */

static void draw_report_screen(SDL_Renderer *r, float sx, float sy,
                               bool keyboard, ActiveField active)
{
    background(r, sx, sy);
    rect(r, sx, sy, 0, 0, 420, 150, BG_R, BG_G, BG_B);
    label(r, sx, sy, 25, 43, "‹  BACK", MUTED_R, MUTED_G, MUTED_B);
    label_size(r, sx, sy, 25, 78, "Create a report", INK_R, INK_G, INK_B, 24);
    label(r, sx, sy, 25, 116, "Help the campus team understand what needs attention.",
          MUTED_R, MUTED_G, MUTED_B);
    if (keyboard) {
        done_button(r, sx, sy);
        card(r, sx, sy, 16, 140, 388, 365);
        label(r, sx, sy, 32, 153, "YOUR REPORT", RED_R, RED_G, RED_B);
        field(r, sx, sy, 220, 52, "PROBLEM TITLE", title, active == FIELD_TITLE);
        field(r, sx, sy, 310, 52, "CAMPUS LOCATION", location, active == FIELD_LOCATION);
        field(r, sx, sy, 400, 85, "DESCRIPTION", description,
              active == FIELD_DESCRIPTION);
        return;
    }
    card(r, sx, sy, 16, 170, 388, 710);
    label(r, sx, sy, 32, 190, "TELL US WHAT HAPPENED",
          RED_R, RED_G, RED_B);
    label(r, sx, sy, 32, 220, "Clear details help us take the right action.",
          MUTED_R, MUTED_G, MUTED_B);
    field(r, sx, sy, 275, 55, "PROBLEM TITLE", title, active == FIELD_TITLE);
    field(r, sx, sy, 375, 55, "CAMPUS LOCATION", location, active == FIELD_LOCATION);
    field(r, sx, sy, 475, 100, "DESCRIPTION", description,
          active == FIELD_DESCRIPTION);
    label(r, sx, sy, 25, 605, "CATEGORY", MUTED_R, MUTED_G, MUTED_B);
    rounded(r, sx, sy, 20, 635, 380, 55, 14, 248, 244, 238);
    label(r, sx, sy, 35, 655, categories[category], RED_R, RED_G, RED_B);
    label(r, sx, sy, 365, 655, "⌄", MUTED_R, MUTED_G, MUTED_B);
    label(r, sx, sy, 25, 693, "URGENCY", MUTED_R, MUTED_G, MUTED_B);
    rounded(r, sx, sy, 20, 715, 380, 55, 14, 248, 244, 238);
    Uint8 cr, cg, cb;
    severity_color(severity, &cr, &cg, &cb);
    label(r, sx, sy, 35, 735, severities[severity], cr, cg, cb);
    label(r, sx, sy, 365, 735, "⌄", MUTED_R, MUTED_G, MUTED_B);
    if (error_message[0]) label(r, sx, sy, 25, 778, error_message, 190, 35, 45);
    button(r, sx, sy, 20, 800, 380, 65, "SUBMIT REPORT   →", true);
}

/* =========================================================
   COMMUNITY
   ========================================================= */

static void draw_incidents(SDL_Renderer *r, float sx, float sy,
                           int filter, float scroll,
                           bool keyboard, ActiveField active)
{
    size_t count = filtered_count(filter, search_query);
    char summary[96];
    background(r, sx, sy);
    header(r, sx, sy, "Campus community", "ISSUES SHARED BY THE COMMUNITY", false);
    if (keyboard && active == FIELD_SEARCH) done_button(r, sx, sy);
    const char *names[] = {"ALL POSTS", "FACILITIES", "CLEANLINESS", "SAFETY", "INTERNET", "OTHER"};
    int filters[] = {-1, 0, 1, 2, 3, 4};
    for (int i = 0; i < 6; i++) {
        float x = (i % 2) ? 211 : 16;
        float y = 170 + (i / 2) * 40;
        bool selected = filter == filters[i];
        rounded(r, sx, sy, x, y, 193, 32, 11,
                selected ? RED_R : 255, selected ? RED_G : 255,
                selected ? RED_B : 255);
        centered_label(r, sx, sy, x + 96.5f, y + 16,
                       names[i], selected ? 255 : MUTED_R,
                       selected ? 255 : MUTED_G,
                       selected ? 255 : MUTED_B);
    }
    rounded(r, sx, sy, 16, 294, 388, 42, 14,
            active == FIELD_SEARCH ? 255 : 239,
            active == FIELD_SEARCH ? 252 : 235,
            active == FIELD_SEARCH ? 249 : 229);
    label(r, sx, sy, 30, 307,
          search_query[0] ? search_query : "⌕  Search campus posts",
          search_query[0] ? INK_R : MUTED_R,
          search_query[0] ? INK_G : MUTED_G,
          search_query[0] ? INK_B : MUTED_B);
    if (active == FIELD_SEARCH)
        draw_text_cursor(r, sx, sy, 30, 307, search_query);
    snprintf(summary, sizeof(summary), "%u POSTS  ·  COMMUNITY PULSE", (unsigned)count);
    label(r, sx, sy, 22, 340, summary, RED_R, RED_G, RED_B);

    /* Feed viewport begins below the summary label, so scrolling can never
       paint over the title, filters, search field, or post count. */
    SDL_Rect feed_clip = {
        (int)floorf(18.0f * sx),
        (int)floorf(map_y(370.0f) * sy),
        (int)ceilf(384.0f * sx),
        (int)ceilf(map_h(440.0f) * sy)
    };
    SDL_SetRenderClipRect(r, &feed_clip);

    if (count == 0) {
        card(r, sx, sy, 18, 382, 384, 150);
        label_size(r, sx, sy, 38, 418,
                   report_count ? "Nothing matches just yet." : "A quieter campus starts here.",
                   INK_R, INK_G, INK_B, 18);
        label(r, sx, sy, 38, 458,
              report_count ? "Try another search or category." : "No posts have been shared yet.",
              MUTED_R, MUTED_G, MUTED_B);
        if (!report_count)
            label(r, sx, sy, 38, 490, "Be the first to speak up.", MUTED_R, MUTED_G, MUTED_B);
        SDL_SetRenderClipRect(r, NULL);
        return;
    }

    for (size_t row = 0; row < count; row++) {
        size_t index = filtered_index(row, filter, search_query);
        float y = 380 + row * 160.0f - scroll;
        if (index == (size_t)-1 || y + 146.0f <= 370.0f || y >= 810.0f)
            continue;

        ReportRecord *item = &reports[index];
        SocialRecord *social_item = &social[index];
        char meta[128], detail[80], like_text[32], dislike_text[32], comment_text[32];
        Uint8 cr, cg, cb, sr, sg, sb;
        severity_color(item->severity, &cr, &cg, &cb);
        status_color(item->status, &sr, &sg, &sb);
        snprintf(meta, sizeof(meta), "%s  ·  %s", categories[item->category], severities[item->severity]);
        snprintf(detail, sizeof(detail), "%.24s  ·  %.30s", item->location, item->description);
        snprintf(like_text, sizeof(like_text), "LIKE  %d", social_item->likes);
        snprintf(dislike_text, sizeof(dislike_text), "DISLIKE  %d", social_item->dislikes);
        snprintf(comment_text, sizeof(comment_text), "COMMENT  %d", social_item->comment_count);

        card(r, sx, sy, 18, y, 384, 146);
        rounded(r, sx, sy, 18, y, 4, 146, 2, cr, cg, cb);
        label_size(r, sx, sy, 34, y + 9, item->title, INK_R, INK_G, INK_B, 16);
        label(r, sx, sy, 34, y + 34, meta, cr, cg, cb);
        rounded(r, sx, sy, 292, y + 29, 96, 24, 8, 245, 239, 232);
        draw_text_centered(r, sx, sy, 340, y + 41,
                           status_name(item->status), sr, sg, sb, 11);
        line(r, sx, sy, 34, y + 62, 350, 237, 231, 222);
        label(r, sx, sy, 34, y + 69, detail, MUTED_R, MUTED_G, MUTED_B);
        snprintf(detail, sizeof(detail), "%d CONFIRMATIONS", item->confirmations);
        label(r, sx, sy, 34, y + 91, detail, RED_R, RED_G, RED_B);

        /* Three compact, individually tappable social actions. */
        rounded(r, sx, sy, 29, y + 113, 108, 26, 9,
                social_item->reaction == 1 ? 239 : 246,
                social_item->reaction == 1 ? 222 : 241,
                social_item->reaction == 1 ? 225 : 235);
        rounded(r, sx, sy, 145, y + 113, 112, 26, 9,
                social_item->reaction == -1 ? 239 : 246,
                social_item->reaction == -1 ? 222 : 241,
                social_item->reaction == -1 ? 225 : 235);
        rounded(r, sx, sy, 265, y + 113, 126, 26, 9, 246, 241, 235);
        draw_text_centered(r, sx, sy, 83, y + 126, like_text,
                           social_item->reaction == 1 ? RED_R : MUTED_R,
                           social_item->reaction == 1 ? RED_G : MUTED_G,
                           social_item->reaction == 1 ? RED_B : MUTED_B, 11);
        draw_text_centered(r, sx, sy, 201, y + 126, dislike_text,
                           social_item->reaction == -1 ? RED_R : MUTED_R,
                           social_item->reaction == -1 ? RED_G : MUTED_G,
                           social_item->reaction == -1 ? RED_B : MUTED_B, 11);
        draw_text_centered(r, sx, sy, 328, y + 126, comment_text,
                           RED_R, RED_G, RED_B, 11);
    }
    SDL_SetRenderClipRect(r, NULL);
}

static void draw_comments(SDL_Renderer *r, float sx, float sy,
                          size_t selected, bool keyboard, ActiveField active)
{
    background(r, sx, sy);
    header(r, sx, sy, "Conversation", "COMMENTS ON THIS CAMPUS REPORT", false);
    if (keyboard) done_button(r, sx, sy);
    if (selected >= report_count) return;
    ReportRecord *item = &reports[selected];
    char count_line[64];
    card(r, sx, sy, 18, 175, 384, 118);
    label_size(r, sx, sy, 34, 193, item->title, INK_R, INK_G, INK_B, 17);
    label(r, sx, sy, 34, 225, item->location, MUTED_R, MUTED_G, MUTED_B);
    snprintf(count_line, sizeof(count_line), "%d COMMENTS", social[selected].comment_count);
    label(r, sx, sy, 34, 258, count_line, RED_R, RED_G, RED_B);

    if (!keyboard) {
        SDL_Rect clip = {(int)floorf(18.0f*sx), (int)floorf(map_y(310)*sy),
                         (int)ceilf(384.0f*sx), (int)ceilf(map_h(350.0f)*sy)};
        SDL_SetRenderClipRect(r, &clip);
        int total = social[selected].comment_count;
        if (!total) {
            card(r, sx, sy, 18, 330, 384, 100);
            label(r, sx, sy, 36, 365, "No comments yet. Start the conversation.", MUTED_R, MUTED_G, MUTED_B);
        } else {
            for (int i = 0; i < total; i++) {
                float y = 320 + i * 58.0f;
                card(r, sx, sy, 18, y, 384, 50);
                label(r, sx, sy, 32, y + 17, social[selected].comments[i], INK_R, INK_G, INK_B);
            }
        }
        SDL_SetRenderClipRect(r, NULL);
    }

    /* Keep the composer low in the available area while the IME is open.
       The comment list is hidden in this mode, leaving a dedicated composer
       zone that does not collide with the report summary above. */
    float input_y = keyboard ? 455.0f : 710.0f;
    float button_y = keyboard ? 525.0f : 780.0f;
    label(r, sx, sy, 24, input_y - 30, "ADD A COMMENT", RED_R, RED_G, RED_B);
    rounded(r, sx, sy, 18, input_y, 384, 58, 14,
            active == FIELD_COMMENT ? 255 : 250,
            active == FIELD_COMMENT ? 252 : 247,
            active == FIELD_COMMENT ? 249 : 243);
    label(r, sx, sy, 32, input_y + 19,
          comment_draft[0] ? comment_draft : "Write something constructive...",
          comment_draft[0] ? INK_R : MUTED_R,
          comment_draft[0] ? INK_G : MUTED_G,
          comment_draft[0] ? INK_B : MUTED_B);
    if (active == FIELD_COMMENT)
        draw_text_cursor(r, sx, sy, 32, input_y + 19, comment_draft);
    button(r, sx, sy, 18, button_y, 384, 48, "POST COMMENT", true);
}

/* =========================================================
   PROFILE
   ========================================================= */

static void draw_profile(SDL_Renderer *r, float sx, float sy,
                         bool editing, ActiveField active)
{
    char number[64];
    background(r, sx, sy);
    if (editing) {
        rect(r, sx, sy, 0, 0, 420, 125, BG_R, BG_G, BG_B);
        label(r, sx, sy, 25, 35, "‹  BACK", MUTED_R, MUTED_G, MUTED_B);
        label_size(r, sx, sy, 25, 78, "Edit your profile", INK_R, INK_G, INK_B, 23);
        done_button(r, sx, sy);
        card(r, sx, sy, 16, 140, 388, 365);
        label(r, sx, sy, 32, 163, "YOUR CAMPUS IDENTITY", RED_R, RED_G, RED_B);
        field(r, sx, sy, 210, 55, "DISPLAY NAME", profile_name, active == FIELD_NAME);
        field(r, sx, sy, 300, 55, "DEPARTMENT", profile_department, active == FIELD_DEPARTMENT);
        field(r, sx, sy, 390, 85, "BIO", profile_bio, active == FIELD_BIO);
        return;
    }
    rect(r, sx, sy, 0, 0, 420, 190, 247, 245, 240);
    label(r, sx, sy, 25, 35, "YOUR SPACE", MUTED_R, MUTED_G, MUTED_B);
    label_size(r, sx, sy, 25, 70, "Profile", INK_R, INK_G, INK_B, 27);
    rounded(r, sx, sy, 25, 112, 68, 68, 34, RED_R, RED_G, RED_B);
    char initials[3] = "?";
    if (profile_name[0]) {
        initials[0] = (char)toupper((unsigned char)profile_name[0]);
        initials[1] = '\0';
        for (size_t i = 1; profile_name[i]; i++) {
            if (profile_name[i] == ' ' && profile_name[i + 1]) {
                initials[1] = (char)toupper((unsigned char)profile_name[i + 1]);
                initials[2] = '\0'; break;
            }
        }
    }
    draw_text_centered(r, sx, sy, 59, 146, initials,
                       255, 252, 249, 22);
    label_size(r, sx, sy, 110, 120, profile_name, INK_R, INK_G, INK_B, 18);
    label(r, sx, sy, 110, 151, profile_department, MUTED_R, MUTED_G, MUTED_B);
    card(r, sx, sy, 16, 210, 388, 110);
    label(r, sx, sy, 32, 228, "YOUR CAMPUS ACTIVITY", RED_R, RED_G, RED_B);
    const char *captions[] = {"REPORTS", "IN REVIEW", "RESOLVED"};
    int values[] = {(int)report_count, (int)status_count(1), (int)status_count(2)};
    for (int i = 0; i < 3; i++) {
        snprintf(number, sizeof(number), "%d", values[i]);
        float x = 45 + i * 125.0f;
        label_size(r, sx, sy, x, 255, number, RED_R, RED_G, RED_B, 22);
        label(r, sx, sy, x - 8, 288, captions[i], MUTED_R, MUTED_G, MUTED_B);
    }
    card(r, sx, sy, 16, 337, 388, 110);
    label(r, sx, sy, 32, 353, "A LITTLE ABOUT YOU", RED_R, RED_G, RED_B);
    label(r, sx, sy, 32, 383, profile_bio, INK_R, INK_G, INK_B);
    button(r, sx, sy, 20, 465, 380, 55, "EDIT PROFILE   →", true);
    label(r, sx, sy, 22, 545, "YOUR CONTRIBUTIONS", INK_R, INK_G, INK_B);
    if (!report_count) {
        card(r, sx, sy, 18, 580, 384, 130);
        label(r, sx, sy, 38, 615, "Your story starts here.", RED_R, RED_G, RED_B);
        label(r, sx, sy, 38, 652, "Your campus contributions will appear here.", MUTED_R, MUTED_G, MUTED_B);
    } else {
        size_t visible = report_count < 2 ? report_count : 2;
        for (size_t row = 0; row < visible; row++) {
            size_t index = report_count - 1 - row;
            float y = 575 + row * 100.0f;
            card(r, sx, sy, 18, y, 384, 88);
            label_size(r, sx, sy, 32, y + 12, reports[index].title, INK_R, INK_G, INK_B, 15);
            Uint8 sr, sg, sb;
            status_color(reports[index].status, &sr, &sg, &sb);
            label(r, sx, sy, 32, y + 47, status_name(reports[index].status), sr, sg, sb);
        }
    }
    label(r, sx, sy, 22, 785, "PROFILE SAVED ON THIS DEVICE", MUTED_R, MUTED_G, MUTED_B);
}

/* =========================================================
   DETAILS
   ========================================================= */

static void draw_detail(SDL_Renderer *r, float sx, float sy,
                        size_t selected)
{
    if (selected >= report_count) return;

    ReportRecord *item = &reports[selected];

    background(r, sx, sy);
    header(r, sx, sy, "POST DETAILS", "COMMUNITY ISSUE", true);

    card(r, sx, sy, 18, 180, 384, 610);

    label(r, sx, sy, 34, 215,
          "COMMUNITY REPORT", MUTED_R, MUTED_G, MUTED_B);

    label_size(r, sx, sy, 34, 250,
          item->title, INK_R, INK_G, INK_B, 21);

    line(r, sx, sy, 34, 290, 350, 237, 229, 232);

    rounded(r, sx, sy, 30, 310, 170, 86,
            12, 249, 245, 247);

    label(r, sx, sy, 44, 322,
          "CATEGORY", 135, 112, 119);

    label(r, sx, sy, 44, 355,
          categories[item->category], 65, 45, 50);

    rounded(r, sx, sy, 211, 310, 173, 86,
            12, 249, 245, 247);

    label(r, sx, sy, 225, 322,
          "URGENCY", 135, 112, 119);

    Uint8 cr, cg, cb;
    severity_color(item->severity, &cr, &cg, &cb);

    label(r, sx, sy, 225, 355,
          severities[item->severity], cr, cg, cb);

    label(r, sx, sy, 34, 420,
          "CAMPUS LOCATION", 135, 112, 119);

    label(r, sx, sy, 34, 453,
          item->location, 65, 45, 50);

    line(r, sx, sy, 34, 490, 350, 237, 229, 232);

    label(r, sx, sy, 34, 520,
          "THE DETAILS", 135, 112, 119);

    char wrapped[6][100] = {{0}};
    const char *source = item->description;
    int row = 0;
    int length = 0;

    while (*source && row < 5) {
        while (*source == ' ' || *source == '\n' ||
               *source == '\r')
            source++;

        if (!*source) break;

        const char *start = source;
        size_t word = 0;

        while (source[word] && source[word] != ' ' &&
               source[word] != '\n' && source[word] != '\r')
            word++;

        if (word >= sizeof(wrapped[0]))
            word = sizeof(wrapped[0]) - 1;

        if (length > 0 && length + 1 + (int)word >= 42) {
            row++;
            length = 0;
            if (row >= 5) break;
        }

        if (length > 0) {
            strcat(wrapped[row], " ");
            length++;
        }

        size_t remaining =
            sizeof(wrapped[row]) - strlen(wrapped[row]) - 1;

        size_t copy = word < remaining ? word : remaining;

        strncat(wrapped[row], start, copy);
        length += (int)copy;
        source += word;
    }

    for (int i = 0; i < 5; i++) {
        if (wrapped[i][0])
            label(r, sx, sy, 34, 552 + i * 27,
                  wrapped[i], 65, 45, 50);
    }

    line(r, sx, sy, 30, 695, 354, 237, 229, 232);

    label(r, sx, sy, 34, 708,
          "COMMUNITY STATUS", 135, 112, 119);

    Uint8 sr, sg, sb;
    status_color(item->status, &sr, &sg, &sb);

    rounded(r, sx, sy, 30, 735, 170, 38, 9,
            249, 245, 247);

    label(r, sx, sy, 42, 743,
          status_name(item->status), sr, sg, sb);

    rounded(r, sx, sy, 220, 720, 165, 48, 10,
            RED_R, RED_G, RED_B);

    centered_label(r, sx, sy, 302.5f, 744,
                   "UPDATE", 255, 255, 255);

    char confirmation[64];

    snprintf(confirmation, sizeof(confirmation),
             "SAME ISSUE: %d  + CONFIRM", item->confirmations);

    rounded(r, sx, sy, 24, 775, 372, 32, 8,
            RED_R, RED_G, RED_B);

    draw_text_centered(r, sx, sy, 210, 791,
                       confirmation, 255, 255, 255, 12);
}

/* =========================================================
   CONFIRMATION AND ADMIN
   ========================================================= */

static void draw_confirmation(SDL_Renderer *r, float sx, float sy)
{
    background(r, sx, sy);

    rect(r, sx, sy, 0, 0, 420, 225, RED_R, RED_G, RED_B);

    label(r, sx, sy, 24, 55, "PULSEMAP", 255, 255, 255);
    label(r, sx, sy, 24, 112, "YOU SPOKE UP.", 255, 255, 255);

    label(r, sx, sy, 24, 155,
          "THANK YOU FOR HELPING CAMPUS.",
          239, 211, 220);

    card(r, sx, sy, 20, 275, 380, 150);

    label(r, sx, sy, 40, 310,
          "YOUR REPORT HAS BEEN RECEIVED.",
          RED_R, RED_G, RED_B);

    label(r, sx, sy, 40, 360,
          "THANK YOU FOR MAKING A DIFFERENCE.",
          75, 75, 75);

    button(r, sx, sy, 20, 470, 380, 80,
           "RETURN TO HOME", true);

    button(r, sx, sy, 20, 570, 380, 80,
           "EXPLORE COMMUNITY", false);
}

static void draw_admin(SDL_Renderer *r, float sx, float sy)
{
    char number[32], status_line[128];

    background(r, sx, sy);
    header(r, sx, sy, "Campus overview",
           "LOCAL DEMO ADMIN  ·  NOT SECURE", true);

    card(r, sx, sy, 16, 175, 388, 150);

    label(r, sx, sy, 32, 195,
          "CAMPUS OVERVIEW", RED_R, RED_G, RED_B);

    int values[] = {
        (int)report_count,
        (int)status_count(0),
        (int)status_count(1),
        (int)status_count(2)
    };

    const char *captions[] = {
        "TOTAL", "NEW", "REVIEW", "DONE"
    };

    for (int i = 0; i < 4; i++) {
        snprintf(number, sizeof(number), "%d", values[i]);

        float x = 40 + i * 96.0f;

        Uint8 cr, cg, cb;
        status_color(i == 0 ? 0 : i - 1, &cr, &cg, &cb);

        label(r, sx, sy, x, 240, number, cr, cg, cb);
        label(r, sx, sy, x, 273, captions[i], 90, 75, 80);
    }

    card(r, sx, sy, 16, 340, 388, 75);

    label(r, sx, sy, 32, 357,
          "ACCOUNTABILITY INDEX", RED_R, RED_G, RED_B);

    snprintf(number, sizeof(number), "%d%%", resolution_rate());

    label(r, sx, sy, 32, 382, number, RED_R, RED_G, RED_B);

    label(r, sx, sy, 105, 382,
          "RESOLUTION RATE", 100, 90, 95);

    label(r, sx, sy, 22, 435,
          "RECENT REPORTS - TAP TO MANAGE",
          RED_R, RED_G, RED_B);

    if (!report_count) {
        card(r, sx, sy, 18, 475, 384, 110);

        label(r, sx, sy, 38, 510,
              "NO REPORTS YET", RED_R, RED_G, RED_B);
    } else {
        size_t visible = report_count < 4 ? report_count : 4;

        for (size_t row = 0; row < visible; row++) {
            size_t index = report_count - 1 - row;
            float y = 465 + row * 85.0f;

            card(r, sx, sy, 18, y, 384, 75);

            label(r, sx, sy, 32, y + 10,
                  reports[index].title, 65, 30, 42);

            snprintf(status_line, sizeof(status_line),
                     "%s / %.30s",
                     status_name(reports[index].status),
                     reports[index].location);

            label(r, sx, sy, 32, y + 42,
                  status_line, 100, 85, 90);
        }
    }

    label(r, sx, sy, 24, 802,
          "LOCAL DEMO ONLY  ·  NOT AUTHENTICATED",
          130, 110, 115);
}

/* =========================================================
   MAIN
   ========================================================= */

int main(int argc, char *argv[])
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event event;

    bool running = true;
    bool keyboard_visible = false;

    /*
       This remains true while the profile editor is open,
       even after Android's keyboard has been dismissed.
    */
    bool profile_editing = false;

    AppScreen screen = SCREEN_DASHBOARD;
    ActiveField active = FIELD_NONE;

    float incidents_scroll = 0.0f;
    float incidents_velocity = 0.0f;
    Uint64 last_scroll_motion = 0;
    Uint64 last_frame_ticks = SDL_GetTicks();
    int incident_filter = -1;

    size_t selected_report = 0;
    bool detail_from_admin = false;

    bool finger_down = false;
    bool finger_moved = false;

    float finger_last_y = 0;
    float finger_start_x = 0;
    float finger_start_y = 0;

    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint("SDL_ANDROID_TRAP_BACK_BUTTON", "1");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }

    if (!initialize_text_engine()) {
        SDL_Quit();
        return 1;
    }

    load_reports();
    load_social();
    load_profile();

    if (!SDL_CreateWindowAndRenderer(
            "PulseMap", W, H, 0, &window, &renderer)) {
        SDL_Log("Window creation failed: %s", SDL_GetError());

        shutdown_text_engine();
        SDL_Quit();
        return 1;
    }

    while (running) {
        int output_w = W, output_h = H;
        int window_w = W, window_h = H;

        SDL_GetRenderOutputSize(renderer, &output_w, &output_h);
        SDL_GetWindowSize(window, &window_w, &window_h);

        if (window_w <= 0) window_w = W;
        if (window_h <= 0) window_h = H;

        float sx = output_w / (float)W;
        float sy = output_h / (float)H;

        ui_scale = sx < sy ? sx : sy;
        keyboard_visible = SDL_ScreenKeyboardShown(window);

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
                continue;
            }

            /* ANDROID BACK / ESCAPE */
            if (event.type == SDL_EVENT_KEY_DOWN ||
                event.type == SDL_EVENT_KEY_UP) {

                bool back =
                    event.key.key == SDLK_AC_BACK ||
                    event.key.key == SDLK_ESCAPE ||
                    event.key.scancode == SDL_SCANCODE_AC_BACK;

                if (back) {
                    if (event.type == SDL_EVENT_KEY_DOWN &&
                        !event.key.repeat) {

                        handle_back(
                            window,
                            &screen,
                            &active,
                            &keyboard_visible,
                            &profile_editing
                        );
                    }

                    continue;
                }
            }

            /* TEXT INPUT */
            if (event.type == SDL_EVENT_TEXT_INPUT &&
                active != FIELD_NONE) {

                process_text_input(active, event.text.text);
                continue;
            }

            /* BACKSPACE */
            if (event.type == SDL_EVENT_KEY_DOWN &&
                event.key.key == SDLK_BACKSPACE &&
                active != FIELD_NONE) {

                char *buffer = active_buffer(active);
                if (buffer) erase_before_caret(buffer);
                continue;
            }

            if (event.type == SDL_EVENT_KEY_DOWN && active != FIELD_NONE) {
                if (event.key.key == SDLK_LEFT) { move_caret(active, -1); continue; }
                if (event.key.key == SDLK_RIGHT) { move_caret(active, 1); continue; }
                if (event.key.key == SDLK_DELETE) {
                    char *buffer = active_buffer(active);
                    if (buffer) erase_at_caret(buffer);
                    continue;
                }
            }

            /* COMMUNITY MOUSE WHEEL */
            if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                screen == SCREEN_INCIDENTS) {

                incidents_velocity -= event.wheel.y * 900.0f;
                if (incidents_velocity > 2600.0f) incidents_velocity = 2600.0f;
                if (incidents_velocity < -2600.0f) incidents_velocity = -2600.0f;
                continue;
            }

            /* TOUCH START */
            if (event.type == SDL_EVENT_FINGER_DOWN) {
                finger_down = true;
                finger_moved = false;

                finger_start_x = event.tfinger.x * W;
                finger_start_y = unmap_y(event.tfinger.y * H);
                finger_last_y = finger_start_y;
                last_scroll_motion = SDL_GetTicks();
                incidents_velocity = 0.0f;

                continue;
            }

            /* TOUCH MOVE */
            if (event.type == SDL_EVENT_FINGER_MOTION &&
                finger_down) {

                float current_x = event.tfinger.x * W;
                float current_y = unmap_y(event.tfinger.y * H);

                float dx = current_x - finger_start_x;
                float dy = current_y - finger_start_y;

                if (!finger_moved &&
                    dx * dx + dy * dy > 100)
                    finger_moved = true;

                if (finger_moved &&
                    screen == SCREEN_INCIDENTS &&
                    finger_start_y >= 370.0f &&
                    finger_start_y < 810.0f) {

                    float delta_y = current_y - finger_last_y;
                    incidents_scroll -= delta_y;

                    Uint64 motion_now = SDL_GetTicks();
                    Uint64 elapsed_ms = motion_now - last_scroll_motion;
                    if (elapsed_ms > 0) {
                        float instantaneous = -delta_y * 1000.0f /
                                              (float)elapsed_ms;

                        /* Low-pass the finger velocity to avoid jerky fling spikes. */
                        incidents_velocity = incidents_velocity * 0.58f +
                                             instantaneous * 0.42f;
                        if (incidents_velocity > 3000.0f)
                            incidents_velocity = 3000.0f;
                        if (incidents_velocity < -3000.0f)
                            incidents_velocity = -3000.0f;
                    }
                    last_scroll_motion = motion_now;

                    float max_scroll =
                        max_incident_scroll(incident_filter, search_query);
                    if (incidents_scroll < 0) {
                        incidents_scroll = 0;
                        incidents_velocity = 0;
                    }
                    if (incidents_scroll > max_scroll) {
                        incidents_scroll = max_scroll;
                        incidents_velocity = 0;
                    }
                }

                finger_last_y = current_y;
                continue;
            }

            /* TOUCH RELEASE */
            float tx = -1;
            float ty = -1;

            if (event.type == SDL_EVENT_FINGER_UP &&
                finger_down) {

                if (!finger_moved) {
                    tx = event.tfinger.x * W;
                    ty = unmap_y(event.tfinger.y * H);
                }

                finger_down = false;
                finger_moved = false;

            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                continue;
            }

            if (tx < 0 || ty < 0)
                continue;

            /* BOTTOM NAVIGATION */

            if (!profile_editing &&
                (screen == SCREEN_DASHBOARD ||
                 screen == SCREEN_INCIDENTS ||
                 screen == SCREEN_DETAIL ||
                 screen == SCREEN_PROFILE) &&
                ty >= 815) {

                stop_text_input(window, &active);

                if (tx < 105) {
                    screen = SCREEN_DASHBOARD;

                } else if (tx < 210) {
                    incidents_scroll = 0;
                    incidents_velocity = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';
                    screen = SCREEN_INCIDENTS;

                } else if (tx < 315) {
                    clear_report();
                    screen = SCREEN_REPORT;

                } else {
                    screen = SCREEN_PROFILE;
                }

                continue;
            }

            /* DASHBOARD */

            if (screen == SCREEN_DASHBOARD) {
                if (ty >= 421 && ty <= 537 &&
                    tx >= 16 && tx <= 404) {

                    clear_report();
                    screen = SCREEN_REPORT;

                } else if ((ty >= 552 && ty <= 641 &&
                            tx >= 16 && tx <= 404) ||
                           (ty >= 656 && ty <= 744 &&
                            tx >= 16 && tx <= 404)) {

                    incidents_scroll = 0;
                    incidents_velocity = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';
                    screen = SCREEN_INCIDENTS;

                } else if (ty >= 765 && ty <= 805 &&
                           tx >= 16 && tx <= 404) {

                    screen = SCREEN_ADMIN;
                }
            }

            /* REPORT FORM */

            else if (screen == SCREEN_REPORT) {
                if (ty >= 30 && ty <= 110 && tx >= 15 && tx <= 180) {
                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;
                    continue;
                }

                if (keyboard_visible && ty >= 25 && ty <= 90 &&
                    tx >= 315 && tx <= 405) {
                    stop_text_input(window, &active);
                    continue;
                }

                if (keyboard_visible) {
                    if (ty >= 205 && ty <= 280) {
                        activate_field(window, &active, FIELD_TITLE);
                        place_caret_from_x(active, tx, 35);
                    } else if (ty >= 295 && ty <= 370) {
                        activate_field(window, &active, FIELD_LOCATION);
                        place_caret_from_x(active, tx, 35);
                    } else if (ty >= 385 && ty <= 490) {
                        activate_field(window, &active, FIELD_DESCRIPTION);
                        place_caret_from_x(active, tx, 35);
                    }
                } else {
                    if (ty >= 255 && ty <= 350) {
                        activate_field(window, &active, FIELD_TITLE);
                        place_caret_from_x(active, tx, 35);
                    } else if (ty >= 355 && ty <= 450) {
                        activate_field(window, &active, FIELD_LOCATION);
                        place_caret_from_x(active, tx, 35);
                    } else if (ty >= 455 && ty <= 590) {
                        activate_field(window, &active, FIELD_DESCRIPTION);
                        place_caret_from_x(active, tx, 35);
                    } else if (ty >= 635 && ty <= 695) {
                        stop_text_input(window, &active);
                        category = (category + 1) % 5;
                    } else if (ty >= 715 && ty <= 775) {
                        stop_text_input(window, &active);
                        severity = (severity + 1) % 4;
                    } else if (ty >= 800 && ty <= 870) {
                        stop_text_input(window, &active);
                        submit_report(&screen);
                    }
                }
            }

            /* COMMUNITY */

            else if (screen == SCREEN_INCIDENTS) {
                if (keyboard_visible &&
                    ty >= 25 && ty <= 90 &&
                    tx >= 315 && tx <= 405) {

                    stop_text_input(window, &active);
                    continue;

                } else if (ty >= 35 && ty <= 115 &&
                           tx >= 15 && tx <= 180) {

                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;

                } else if (ty >= 294 && ty <= 336 &&
                           tx >= 16 && tx <= 404) {

                    activate_field(window, &active, FIELD_SEARCH);
                    place_caret_from_x(active, tx, 30);
                    incidents_scroll = 0;
                    incidents_velocity = 0;

                } else if (ty >= 170 && ty <= 207) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = -1;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 0;

                    incidents_scroll = 0;
                    incidents_velocity = 0;

                } else if (ty >= 210 && ty <= 247) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = 1;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 2;

                    incidents_scroll = 0;
                    incidents_velocity = 0;

                } else if (ty >= 250 && ty <= 287) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = 3;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 4;

                    incidents_scroll = 0;
                    incidents_velocity = 0;

                } else if (report_count == 0 &&
                           ty >= 570 && ty <= 645) {

                    clear_report();
                    screen = SCREEN_REPORT;

                } else if (filtered_count(incident_filter, search_query) > 0 &&
                           ty >= 355 && ty <= 810) {

                    float content_y =
                        ty - 380 + incidents_scroll;

                    if (content_y >= 0) {
                        size_t row = (size_t)(content_y / 160);

                        size_t index = filtered_index(
                            row, incident_filter, search_query
                        );

                        float within_row = content_y - (float)row * 160;

                        if (index != (size_t)-1 && within_row >= 113 && within_row <= 141) {
                            if (tx >= 29 && tx <= 137) {
                                stop_text_input(window, &active);
                                add_reaction(index, 1);
                            } else if (tx >= 145 && tx <= 257) {
                                stop_text_input(window, &active);
                                add_reaction(index, -1);
                            } else if (tx >= 265 && tx <= 391) {
                                stop_text_input(window, &active);
                                selected_report = index;
                                comment_draft[0] = '\0';
                                screen = SCREEN_COMMENTS;
                            }
                        } else if (within_row >= 0 && within_row <= 108) {
                            stop_text_input(window, &active);
                            selected_report = index;
                            detail_from_admin = false;
                            screen = SCREEN_DETAIL;
                        }
                    }
                }
            }

            /* COMMENTS */
            else if (screen == SCREEN_COMMENTS) {
                if (keyboard_visible && ty >= 25 && ty <= 90 && tx >= 315 && tx <= 405) {
                    stop_text_input(window, &active);
                } else if (ty >= 35 && ty <= 115 && tx >= 15 && tx <= 180) {
                    stop_text_input(window, &active);
                    screen = SCREEN_INCIDENTS;
                } else if (ty >= (keyboard_visible ? 445 : 700) && ty <= (keyboard_visible ? 520 : 775) && tx >= 18 && tx <= 402) {
                    activate_field(window, &active, FIELD_COMMENT);
                    place_caret_from_x(active, tx, 32);
                } else if (ty >= (keyboard_visible ? 520 : 780) && ty <= (keyboard_visible ? 590 : 840) && tx >= 18 && tx <= 402) {
                    stop_text_input(window, &active);
                    if (add_comment(selected_report)) {
                        /* Keep the latest comment in view; feed stays underneath. */
                    }
                }
            }

            /* PROFILE */

            else if (screen == SCREEN_PROFILE) {


                if (profile_editing) {

                    /*
                       BACK BUTTON:
                       Works whether the keyboard is open or closed.
                    */
                    if (ty >= 25 && ty <= 90 &&
                        tx >= 15 && tx <= 180) {

                        stop_text_input(window, &active);
                        save_profile();

                        profile_editing = false;
                        keyboard_visible = false;
                        continue;
                    }

                    /*
                       DONE BUTTON:
                       Saves and returns to the normal profile.
                    */
                    if (ty >= 25 && ty <= 90 &&
                        tx >= 315 && tx <= 405) {

                        stop_text_input(window, &active);
                        save_profile();

                        profile_editing = false;
                        keyboard_visible = false;
                        continue;
                    }

                    /*
                       These fields work whether Android's
                       keyboard is visible or hidden.
                    */
                    if (ty >= 190 && ty <= 275) {
                        activate_field(window, &active, FIELD_NAME);
                        place_caret_from_x(active, tx, 35);
                    }
                    else if (ty >= 280 && ty <= 365) {
                        activate_field(window, &active, FIELD_DEPARTMENT);
                        place_caret_from_x(active, tx, 35);
                    }
                    else if (ty >= 375 && ty <= 485) {
                        activate_field(window, &active, FIELD_BIO);
                        place_caret_from_x(active, tx, 35);
                    }
                }
                else {

                    if (ty >= 35 && ty <= 100 &&
                        tx >= 15 && tx <= 180) {

                        screen = SCREEN_DASHBOARD;
                    }
                    else if (ty >= 465 && ty <= 520 &&
                             tx >= 20 && tx <= 400) {

                        profile_editing = true;
                        activate_field(window, &active, FIELD_NAME);
                        place_caret_from_x(active, tx, 35);
                    }
                }
            }

            /* DETAILS */

            else if (screen == SCREEN_DETAIL) {
                if (ty >= 35 && ty <= 115 &&
                    tx >= 15 && tx <= 180) {

                    screen = detail_from_admin
                        ? SCREEN_ADMIN : SCREEN_INCIDENTS;

                } else if (selected_report < report_count &&
                           ty >= 700 && ty <= 765 &&
                           tx >= 18 && tx <= 402) {

                    int previous = reports[selected_report].status;

                    reports[selected_report].status =
                        (previous + 1) % 3;

                    if (!save_reports())
                        reports[selected_report].status = previous;

                } else if (selected_report < report_count &&
                           ty >= 770 && ty <= 810 &&
                           tx >= 18 && tx <= 402) {

                    int previous =
                        reports[selected_report].confirmations;

                    if (previous < 999999) {
                        reports[selected_report].confirmations++;

                        if (!save_reports())
                            reports[selected_report].confirmations = previous;
                    }
                }
            }

            /* CONFIRMATION */

            else if (screen == SCREEN_CONFIRMATION) {
                if (ty >= 470 && ty <= 550) {
                    clear_report();
                    screen = SCREEN_DASHBOARD;

                } else if (ty >= 570 && ty <= 650) {
                    clear_report();

                    incidents_scroll = 0;
                    incidents_velocity = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';

                    screen = SCREEN_INCIDENTS;
                }
            }

            /* ADMIN */

            else if (screen == SCREEN_ADMIN) {
                if (ty >= 35 && ty <= 115 &&
                    tx >= 15 && tx <= 180) {

                    screen = SCREEN_DASHBOARD;

                } else if (report_count > 0 &&
                           ty >= 465 && ty < 805) {

                    size_t row = (size_t)((ty - 465) / 85);
                    size_t visible =
                        report_count < 4 ? report_count : 4;

                    if (row < visible) {
                        selected_report = report_count - 1 - row;
                        detail_from_admin = true;
                        screen = SCREEN_DETAIL;
                    }
                }
            }
        }

        Uint64 frame_now = SDL_GetTicks();
        float frame_dt = (float)(frame_now - last_frame_ticks) / 1000.0f;
        last_frame_ticks = frame_now;
        if (frame_dt > 0.05f) frame_dt = 0.05f;
        if (frame_dt < 0.0f) frame_dt = 0.0f;

        if (screen == SCREEN_INCIDENTS && !finger_down &&
            fabsf(incidents_velocity) > 8.0f) {
            float max_scroll =
                max_incident_scroll(incident_filter, search_query);
            incidents_scroll += incidents_velocity * frame_dt;
            incidents_velocity *= powf(0.12f, frame_dt);

            if (incidents_scroll < 0.0f) {
                incidents_scroll = 0.0f;
                incidents_velocity = 0.0f;
            } else if (incidents_scroll > max_scroll) {
                incidents_scroll = max_scroll;
                incidents_velocity = 0.0f;
            }
        } else if (fabsf(incidents_velocity) <= 8.0f) {
            incidents_velocity = 0.0f;
        }

        keyboard_visible = SDL_ScreenKeyboardShown(window);

        if (active != FIELD_NONE) {
            int anchor_y = 220;
            if (screen == SCREEN_COMMENTS) anchor_y = keyboard_visible ? 455 : 710;
            else if (screen == SCREEN_INCIDENTS) anchor_y = 294;
            else if (screen == SCREEN_REPORT) {
                if (active == FIELD_TITLE) anchor_y = keyboard_visible ? 220 : 275;
                else if (active == FIELD_LOCATION) anchor_y = keyboard_visible ? 310 : 375;
                else if (active == FIELD_DESCRIPTION) anchor_y = keyboard_visible ? 400 : 475;
            } else if (screen == SCREEN_PROFILE) {
                if (active == FIELD_NAME) anchor_y = 210;
                else if (active == FIELD_DEPARTMENT) anchor_y = 300;
                else if (active == FIELD_BIO) anchor_y = 390;
            }
            SDL_Rect ime_area = {28, (int)map_y((float)anchor_y), 360, 48};
            SDL_SetTextInputArea(window, &ime_area, 12);
        }

        color(renderer, BG_R, BG_G, BG_B);
        SDL_RenderClear(renderer);

        switch (screen) {
            case SCREEN_DASHBOARD:
                draw_dashboard(renderer, sx, sy);
                break;

            case SCREEN_REPORT:
                draw_report_screen(renderer, sx, sy,
                                   keyboard_visible, active);
                break;

            case SCREEN_INCIDENTS:
                draw_incidents(renderer, sx, sy,
                               incident_filter, incidents_scroll,
                               keyboard_visible, active);
                break;

            case SCREEN_DETAIL:
                if (selected_report >= report_count) {
                    screen = detail_from_admin
                        ? SCREEN_ADMIN : SCREEN_INCIDENTS;
                } else {
                    draw_detail(renderer, sx, sy, selected_report);
                }
                break;

            case SCREEN_CONFIRMATION:
                draw_confirmation(renderer, sx, sy);
                break;

            case SCREEN_ADMIN:
                draw_admin(renderer, sx, sy);
                break;

            case SCREEN_PROFILE:
                draw_profile(renderer, sx, sy,
                             profile_editing, active);
                break;

            case SCREEN_COMMENTS:
                draw_comments(renderer, sx, sy, selected_report,
                              keyboard_visible, active);
                break;
        }

        if (!profile_editing &&
            (screen == SCREEN_DASHBOARD ||
             screen == SCREEN_INCIDENTS ||
             screen == SCREEN_DETAIL ||
             screen == SCREEN_PROFILE)) {

            bottom_nav(renderer, sx, sy, screen);
        }

        /* Dark wine strip in the reserved status-bar safe area. This keeps
           Android's status icons legible against a consistent dark contrast. */
        SDL_FRect status_bar = {0.0f, 0.0f, (float)output_w,
                                map_y(0.0f) * sy};
        color(renderer, 76, 13, 34);
        SDL_RenderFillRect(renderer, &status_bar);

        SDL_RenderPresent(renderer);
        SDL_Delay(8);
    }

    if (active != FIELD_NONE)
        SDL_StopTextInput(window);

    save_profile();
    save_social();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);

    shutdown_text_engine();
    SDL_Quit();

    return 0;
}
