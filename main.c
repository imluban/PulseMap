#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>

#define SCREEN_W 420
#define SCREEN_H 900
#define RED_R 127
#define RED_G 23
#define RED_B 52
#define MAX_REPORTS 100
#define REPORT_FILE_NAME "reports.dat"
#define BG_R 248
#define BG_G 246
#define BG_B 247
#define TEXT_CACHE_SIZE 384

typedef enum {
    SCREEN_DASHBOARD,
    SCREEN_REPORT,
    SCREEN_INCIDENTS,
    SCREEN_DETAIL,
    SCREEN_CONFIRMATION,
    SCREEN_ADMIN
} AppScreen;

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

typedef enum {
    FIELD_NONE = -1,
    FIELD_TITLE,
    FIELD_LOCATION,
    FIELD_DESCRIPTION,
    FIELD_SEARCH
} ActiveField;

typedef struct {
    char text[512];
    Uint8 r, g, b;
    int font_size;
    SDL_Texture *texture;
    int width, height;
    uint32_t last_used;
} TextCacheEntry;

static ReportRecord reports[MAX_REPORTS];
static size_t report_count = 0;

static char title[96] = "";
static char location[96] = "";
static char description[256] = "";
static char search_query[96] = "";
static char error_message[100] = "";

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
static TextCacheEntry text_cache[TEXT_CACHE_SIZE];
static uint32_t text_cache_clock = 0;

/* =========================================================
   ROBOTO TEXT ENGINE
   ========================================================= */

static void clear_text_cache(void)
{
    for (int i = 0; i < TEXT_CACHE_SIZE; i++) {
        if (text_cache[i].texture) {
            SDL_DestroyTexture(text_cache[i].texture);
            text_cache[i].texture = NULL;
        }

        text_cache[i].text[0] = '\0';
        text_cache[i].last_used = 0;
    }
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

static bool initialize_text_engine(void)
{
    if (!TTF_Init()) {
        SDL_Log("SDL_ttf initialization failed: %s", SDL_GetError());
        return false;
    }

    /*
       SDL Android resolves packaged assets from the assets directory.
       Font location inside APK: assets/fonts/Roboto.ttf
    */

    font = TTF_OpenFont("fonts/Roboto.ttf", 14.0f);

    if (!font) {
        SDL_Log("Roboto font could not be opened: %s", SDL_GetError());
        TTF_Quit();
        return false;
    }

    TTF_SetFontHinting(font, TTF_HINTING_NORMAL);

    SDL_Log("Roboto typography initialized successfully.");
    return true;
}

static TextCacheEntry *get_text_texture(
    SDL_Renderer *renderer,
    const char *text,
    Uint8 red,
    Uint8 green,
    Uint8 blue,
    int font_size)
{
    if (!font || !text || !text[0]) return NULL;

    if (font_size < 9) font_size = 9;
    if (font_size > 14) font_size = 14;

    for (int i = 0; i < TEXT_CACHE_SIZE; i++) {
        TextCacheEntry *entry = &text_cache[i];

        if (entry->texture &&
            entry->font_size == font_size &&
            entry->r == red &&
            entry->g == green &&
            entry->b == blue &&
            strcmp(entry->text, text) == 0) {

            entry->last_used = ++text_cache_clock;
            return entry;
        }
    }

    int target = 0;
    uint32_t oldest = UINT32_MAX;

    for (int i = 0; i < TEXT_CACHE_SIZE; i++) {
        if (!text_cache[i].texture) {
            target = i;
            oldest = 0;
            break;
        }

        if (text_cache[i].last_used < oldest) {
            oldest = text_cache[i].last_used;
            target = i;
        }
    }

    TextCacheEntry *entry = &text_cache[target];

    if (entry->texture) {
        SDL_DestroyTexture(entry->texture);
        entry->texture = NULL;
    }

    TTF_SetFontSize(font, (float)font_size);

    SDL_Color color = {red, green, blue, 255};

    SDL_Surface *surface = TTF_RenderText_Blended(
        font, text, 0, color
    );

    if (!surface) return NULL;

    SDL_Texture *texture =
        SDL_CreateTextureFromSurface(renderer, surface);

    if (!texture) {
        SDL_DestroySurface(surface);
        return NULL;
    }

    entry->texture = texture;
    entry->width = surface->w;
    entry->height = surface->h;
    entry->font_size = font_size;
    entry->r = red;
    entry->g = green;
    entry->b = blue;
    entry->last_used = ++text_cache_clock;

    snprintf(entry->text, sizeof(entry->text), "%s", text);

    SDL_DestroySurface(surface);

    return entry;
}

static void draw_text(SDL_Renderer *renderer,
                      float sx, float sy,
                      float x, float y,
                      const char *text,
                      Uint8 red, Uint8 green, Uint8 blue)
{
    if (!text || !text[0]) return;

    if (!font) return;

    char fitted[512];

    snprintf(fitted, sizeof(fitted), "%s", text);

    float max_width = SCREEN_W - x - 14;

    if (max_width < 5) return;

    int chosen_size = 14;
    int measured_width = 0;
    int measured_height = 0;

    TTF_SetFontSize(font, 14.0f);

    if (!TTF_GetStringSize(font, fitted, 0,
                           &measured_width, &measured_height))
        return;

    for (int size = 14; size >= 9; size--) {
        TTF_SetFontSize(font, (float)size);

        if (TTF_GetStringSize(font, fitted, 0,
                              &measured_width, &measured_height) &&
            measured_width <= max_width) {
            chosen_size = size;
            break;
        }

        chosen_size = size;
    }

    /*
       If a string is still too long, shorten it safely at a UTF-8
       boundary and add an ellipsis.
    */

    TTF_SetFontSize(font, (float)chosen_size);

    if (TTF_GetStringSize(font, fitted, 0,
                          &measured_width, &measured_height) &&
        measured_width > max_width) {

        size_t length = strlen(fitted);

        while (length > 0) {
            if (length >= 3 &&
                ((unsigned char)fitted[length - 1] & 0xC0) == 0x80) {
                length--;
                continue;
            }

            fitted[length] = '\0';

            if (length + 3 < sizeof(fitted)) {
                fitted[length] = '.';
                fitted[length + 1] = '.';
                fitted[length + 2] = '.';
                fitted[length + 3] = '\0';
            }

            if (!TTF_GetStringSize(font, fitted, 0,
                                   &measured_width, &measured_height))
                break;

            if (measured_width <= max_width) break;

            fitted[length] = '\0';
            length--;
        }
    }

    TextCacheEntry *entry = get_text_texture(
        renderer, fitted, red, green, blue, chosen_size
    );

    if (!entry || !entry->texture) return;

    SDL_FRect destination = {
        x * sx,
        y * sy,
        entry->width * sx,
        entry->height * sy
    };

    SDL_RenderTexture(renderer, entry->texture, NULL, &destination);
}

/* =========================================================
   DRAWING HELPERS
   ========================================================= */

static void set_color(SDL_Renderer *r, Uint8 red,
                      Uint8 green, Uint8 blue)
{
    SDL_SetRenderDrawColor(r, red, green, blue, 255);
}

static void rect(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w, float h,
                 Uint8 red, Uint8 green, Uint8 blue)
{
    SDL_FRect f = {x * sx, y * sy, w * sx, h * sy};
    set_color(r, red, green, blue);
    SDL_RenderFillRect(r, &f);
}

static void rounded(SDL_Renderer *r, float sx, float sy,
                    float x, float y, float w, float h,
                    float radius,
                    Uint8 red, Uint8 green, Uint8 blue)
{
    set_color(r, red, green, blue);

    if (radius < 1) {
        SDL_FRect f = {x * sx, y * sy, w * sx, h * sy};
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
            (y + row) * sy,
            (w - inset * 2) * sx,
            sy + 0.5f
        };

        SDL_RenderFillRect(r, &f);
    }
}

static void line(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w,
                 Uint8 red, Uint8 green, Uint8 blue)
{
    rect(r, sx, sy, x, y, w, 1, red, green, blue);
}

static void label(SDL_Renderer *r, float sx, float sy,
                  float x, float y, const char *text,
                  Uint8 red, Uint8 green, Uint8 blue)
{
    draw_text(r, sx, sy, x, y, text, red, green, blue);
}

static void page_background(SDL_Renderer *r, float sx, float sy)
{
    rect(r, sx, sy, 0, 0, 420, 900, BG_R, BG_G, BG_B);
}

static void shadow_card(SDL_Renderer *r, float sx, float sy,
                        float x, float y, float w, float h,
                        float radius)
{
    rounded(r, sx, sy, x, y + 3, w, h, radius,
            235, 230, 233);
    rounded(r, sx, sy, x, y, w, h, radius,
            255, 255, 255);
}

static void header(SDL_Renderer *r, float sx, float sy,
                   const char *heading, const char *subheading)
{
    rect(r, sx, sy, 0, 0, 420, 155, RED_R, RED_G, RED_B);
    rect(r, sx, sy, 0, 0, 6, 155, 190, 91, 116);

    label(r, sx, sy, 24, 37, "< BACK", 255, 255, 255);
    label(r, sx, sy, 24, 83, heading, 255, 255, 255);
    label(r, sx, sy, 24, 119, subheading, 239, 211, 220);
}

static void chip(SDL_Renderer *r, float sx, float sy,
                 float x, float y, float w,
                 const char *text, bool selected)
{
    rounded(r, sx, sy, x, y, w, 32, 10,
            selected ? RED_R : 255,
            selected ? RED_G : 255,
            selected ? RED_B : 255);

    label(r, sx, sy, x + 10, y + 10, text,
          selected ? 255 : 100,
          selected ? 255 : 85,
          selected ? 255 : 92);
}

static void button(SDL_Renderer *r, float sx, float sy,
                   float x, float y, float w, float h,
                   const char *text, bool primary)
{
    if (primary) {
        rounded(r, sx, sy, x, y, w, h, 14,
                RED_R, RED_G, RED_B);
        label(r, sx, sy, x + 18, y + h / 2 - 7,
              text, 255, 255, 255);
    } else {
        rounded(r, sx, sy, x, y, w, h, 14,
                249, 240, 243);
        label(r, sx, sy, x + 18, y + h / 2 - 7,
              text, RED_R, RED_G, RED_B);
    }
}

static void field(SDL_Renderer *r, float sx, float sy,
                  float y, float h, const char *heading,
                  const char *value, bool active)
{
    label(r, sx, sy, 25, y - 20, heading, 115, 95, 103);

    rounded(r, sx, sy, 20, y, 380, h, 12,
            active ? 255 : 248,
            active ? 246 : 243,
            active ? 248 : 245);

    if (value[0])
        label(r, sx, sy, 34, y + 18, value, 55, 43, 48);
    else
        label(r, sx, sy, 34, y + 18, "TAP TO TYPE", 155, 140, 147);

    if (active)
        rounded(r, sx, sy, 20, y, 3, h, 2,
                RED_R, RED_G, RED_B);
}

static void done_button(SDL_Renderer *r, float sx, float sy)
{
    rounded(r, sx, sy, 325, 35, 75, 45, 10,
            255, 255, 255);
    label(r, sx, sy, 341, 50, "DONE", RED_R, RED_G, RED_B);
}

static void bottom_nav(SDL_Renderer *r, float sx, float sy,
                       AppScreen screen)
{
    int active = screen == SCREEN_DASHBOARD ? 0 : 1;

    rect(r, sx, sy, 0, 815, 420, 85, 255, 255, 255);
    rect(r, sx, sy, 0, 815, 420, 1, 231, 223, 226);

    const char *names[] = {"HOME", "COMMUNITY", "REPORT"};

    for (int i = 0; i < 3; i++) {
        float x = i * 140.0f;

        if (i == active) {
            rounded(r, sx, sy, x + 10, 827, 120, 58, 14,
                    249, 240, 243);
            rounded(r, sx, sy, x + 48, 827, 44, 3, 2,
                    RED_R, RED_G, RED_B);
        }

        label(r, sx, sy, x + (i == 1 ? 28 : 42), 850, names[i],
              i == active ? RED_R : 125,
              i == active ? RED_G : 115,
              i == active ? RED_B : 120);
    }
}

/* =========================================================
   INPUT
   ========================================================= */

static char *active_buffer(ActiveField field)
{
    switch (field) {
        case FIELD_TITLE: return title;
        case FIELD_LOCATION: return location;
        case FIELD_DESCRIPTION: return description;
        case FIELD_SEARCH: return search_query;
        default: return NULL;
    }
}

static size_t active_capacity(ActiveField field)
{
    switch (field) {
        case FIELD_TITLE: return sizeof(title);
        case FIELD_LOCATION: return sizeof(location);
        case FIELD_DESCRIPTION: return sizeof(description);
        case FIELD_SEARCH: return sizeof(search_query);
        default: return 0;
    }
}

static void process_text_input(ActiveField field, const char *input)
{
    char *buffer = active_buffer(field);
    size_t capacity = active_capacity(field);

    if (!buffer || !input || !capacity) return;

    size_t current = strlen(buffer);
    size_t incoming = strlen(input);

    if (!incoming || current >= capacity - 1 ||
        incoming > capacity - current - 1)
        return;

    memcpy(buffer + current, input, incoming + 1);
}

static void remove_last_character(char *buffer)
{
    size_t length = strlen(buffer);
    if (!length) return;

    length--;

    while (length > 0 &&
           ((unsigned char)buffer[length] & 0xC0) == 0x80)
        length--;

    buffer[length] = '\0';
}

static void stop_text_input(SDL_Window *window, ActiveField *active)
{
    if (*active != FIELD_NONE) {
        SDL_StopTextInput(window);
        SDL_ClearComposition(window);
    }

    *active = FIELD_NONE;
}

static void activate_field(SDL_Window *window, ActiveField *active,
                           ActiveField next)
{
    if (*active == next) return;

    if (*active == FIELD_NONE)
        SDL_StartTextInput(window);

    *active = next;
}

/* =========================================================
   REPORT STORAGE - OLD FORMAT COMPATIBILITY PRESERVED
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

static bool save_reports(void)
{
    char *directory = SDL_GetPrefPath("EastDelta", "PulseMap");
    char path[1024], temporary[1060];
    bool success = false;

    if (!directory) return false;

    if (snprintf(path, sizeof(path), "%s%s",
                 directory, REPORT_FILE_NAME) >= (int)sizeof(path)) {
        SDL_free(directory);
        return false;
    }

    if (snprintf(temporary, sizeof(temporary), "%s.tmp",
                 path) >= (int)sizeof(temporary)) {
        SDL_free(directory);
        return false;
    }

    FILE *file = fopen(temporary, "wb");

    if (file) {
        uint32_t count = (uint32_t)report_count;

        success = fwrite(&count, sizeof(count), 1, file) == 1 &&
            (count == 0 ||
             fwrite(reports, sizeof(ReportRecord), count, file) == count);

        if (success && fflush(file) != 0) success = false;
        if (fclose(file) != 0) success = false;

        if (success && rename(temporary, path) != 0)
            success = false;

        if (!success) remove(temporary);
    }

    SDL_free(directory);
    return success;
}

static void load_reports(void)
{
    char *directory = SDL_GetPrefPath("EastDelta", "PulseMap");
    char path[1024];
    FILE *file;
    uint32_t count = 0;

    report_count = 0;
    if (!directory) return;

    if (snprintf(path, sizeof(path), "%s%s",
                 directory, REPORT_FILE_NAME) >= (int)sizeof(path)) {
        SDL_free(directory);
        return;
    }

    file = fopen(path, "rb");
    if (!file) {
        SDL_free(directory);
        return;
    }

    if (fread(&count, sizeof(count), 1, file) == 1 &&
        count <= MAX_REPORTS) {
        long start = (long)sizeof(count);

        if (fseek(file, 0, SEEK_END) == 0) {
            long file_size = ftell(file);
            long current_size = start +
                (long)count * (long)sizeof(ReportRecord);
            long previous_size = start +
                (long)count * (long)sizeof(PreviousReportRecord);
            long legacy_size = start +
                (long)count * (long)sizeof(LegacyReportRecord);

            if (file_size == current_size &&
                fseek(file, start, SEEK_SET) == 0) {
                if (count == 0 ||
                    fread(reports, sizeof(ReportRecord),
                          count, file) == count)
                    report_count = count;
            } else if (file_size == previous_size &&
                       fseek(file, start, SEEK_SET) == 0) {
                for (uint32_t i = 0; i < count; i++) {
                    PreviousReportRecord old;

                    if (fread(&old, sizeof(old), 1, file) != 1)
                        break;

                    memset(&reports[i], 0, sizeof(reports[i]));
                    memcpy(reports[i].title, old.title, sizeof(old.title));
                    memcpy(reports[i].location, old.location,
                           sizeof(old.location));
                    memcpy(reports[i].description, old.description,
                           sizeof(old.description));

                    reports[i].category = old.category;
                    reports[i].severity = old.severity;
                    reports[i].status = old.status;
                    reports[i].confirmations = 0;
                    report_count++;
                }

                if (report_count != count) report_count = 0;
                else save_reports();
            } else if (file_size == legacy_size &&
                       fseek(file, start, SEEK_SET) == 0) {
                for (uint32_t i = 0; i < count; i++) {
                    LegacyReportRecord old;

                    if (fread(&old, sizeof(old), 1, file) != 1)
                        break;

                    memset(&reports[i], 0, sizeof(reports[i]));
                    memcpy(reports[i].title, old.title, sizeof(old.title));
                    memcpy(reports[i].location, old.location,
                           sizeof(old.location));
                    memcpy(reports[i].description, old.description,
                           sizeof(old.description));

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
    }

    fclose(file);
    SDL_free(directory);
}

static bool has_non_whitespace(const char *value)
{
    while (*value) {
        if (!isspace((unsigned char)*value)) return true;
        value++;
    }

    return false;
}

static bool submit_report(AppScreen *screen)
{
    ReportRecord record;
    ReportRecord oldest;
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
    snprintf(record.description, sizeof(record.description), "%s",
             description);

    record.category = category;
    record.severity = severity;
    record.status = 0;
    record.confirmations = 0;

    if (full) {
        oldest = reports[0];
        memmove(&reports[0], &reports[1],
                (MAX_REPORTS - 1) * sizeof(ReportRecord));
        report_count--;
    }

    reports[report_count++] = record;

    if (!save_reports()) {
        report_count--;

        if (full) {
            memmove(&reports[1], &reports[0],
                    (MAX_REPORTS - 1) * sizeof(ReportRecord));
            reports[0] = oldest;
            report_count++;
        }

        snprintf(error_message, sizeof(error_message),
                 "COULD NOT SAVE REPORT");
        return false;
    }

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
    if (!text || !text[0]) return false;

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
    if (filter >= 0 && item->category != filter) return false;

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

static float max_incident_scroll(int filter, const char *query)
{
    float value =
        (float)filtered_count(filter, query) * 125.0f - 445.0f;

    return value > 0 ? value : 0;
}

static const char *status_name(int status)
{
    if (status == 1) return "UNDER REVIEW";
    if (status == 2) return "RESOLVED";
    return "SUBMITTED";
}

static size_t status_count(int status)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; i++)
        if (reports[i].status == status) count++;

    return count;
}

static int resolution_rate(void)
{
    if (!report_count) return 0;

    return (int)(status_count(2) * 100 / report_count);
}

static void severity_color(int severity,
                           Uint8 *red, Uint8 *green, Uint8 *blue)
{
    switch (severity) {
        case 0: *red = 45; *green = 135; *blue = 80; break;
        case 1: *red = 175; *green = 125; *blue = 35; break;
        case 3: *red = 190; *green = 35; *blue = 45; break;
        default: *red = RED_R; *green = RED_G; *blue = RED_B; break;
    }
}

static void status_color(int status,
                         Uint8 *red, Uint8 *green, Uint8 *blue)
{
    if (status == 2) {
        *red = 38; *green = 135; *blue = 83;
    } else if (status == 1) {
        *red = 175; *green = 125; *blue = 35;
    } else {
        *red = RED_R; *green = RED_G; *blue = RED_B;
    }
}

/* =========================================================
   DASHBOARD
   ========================================================= */

static void draw_dashboard(SDL_Renderer *r, float sx, float sy)
{
    char number[64];
    page_background(r, sx, sy);

    rect(r, sx, sy, 0, 0, 420, 210, RED_R, RED_G, RED_B);
    rect(r, sx, sy, 0, 0, 6, 210, 190, 91, 116);

    label(r, sx, sy, 25, 30, "PULSEMAP", 255, 255, 255);
    label(r, sx, sy, 25, 61, "EAST DELTA UNIVERSITY",
          239, 211, 220);

    rounded(r, sx, sy, 25, 91, 60, 3, 2, 215, 147, 166);

    label(r, sx, sy, 25, 119, "YOUR CAMPUS. YOUR VOICE.",
          255, 255, 255);
    label(r, sx, sy, 25, 158, "LET'S MAKE CAMPUS BETTER TOGETHER.",
          239, 211, 220);

    label(r, sx, sy, 22, 229, "WHAT'S HAPPENING ON CAMPUS?",
          55, 42, 48);
    label(r, sx, sy, 22, 259, "YOUR COMMUNITY, YOUR IMPACT.",
          135, 117, 123);

    shadow_card(r, sx, sy, 16, 292, 388, 112, 15);

    const char *captions[] = {"NEW", "IN REVIEW", "RESOLVED"};
    int values[] = {
        (int)status_count(0),
        (int)status_count(1),
        (int)status_count(2)
    };

    for (int i = 0; i < 3; i++) {
        snprintf(number, sizeof(number), "%d", values[i]);

        float x = 43 + i * 128.0f;
        Uint8 cr, cg, cb;

        status_color(i, &cr, &cg, &cb);

        label(r, sx, sy, x, 316, number, cr, cg, cb);
        label(r, sx, sy, x - 8, 359, captions[i],
              105, 91, 97);

        if (i < 2)
            rect(r, sx, sy, x + 93, 315, 1, 55,
                 237, 230, 233);
    }

    rounded(r, sx, sy, 16, 421, 388, 116, 17,
            RED_R, RED_G, RED_B);

    rounded(r, sx, sy, 345, 438, 40, 40, 20,
            151, 49, 75);

    label(r, sx, sy, 359, 451, "+", 255, 255, 255);
    label(r, sx, sy, 35, 445, "HAVE SOMETHING TO SHARE?",
          245, 220, 228);
    label(r, sx, sy, 35, 475, "REPORT A CAMPUS ISSUE",
          255, 255, 255);
    label(r, sx, sy, 35, 507, "YOUR VOICE CAN MAKE A DIFFERENCE.",
          245, 220, 228);

    shadow_card(r, sx, sy, 16, 552, 388, 89, 14);

    label(r, sx, sy, 32, 568, "CAMPUS PULSE",
          RED_R, RED_G, RED_B);

    snprintf(number, sizeof(number), "%u REPORTS SHARED",
             (unsigned)report_count);

    label(r, sx, sy, 32, 602, number, 75, 62, 68);

    snprintf(number, sizeof(number), "%d%% RESOLVED",
             resolution_rate());

    label(r, sx, sy, 245, 602, number, 38, 135, 83);

    shadow_card(r, sx, sy, 16, 656, 388, 88, 14);

    label(r, sx, sy, 32, 675, "EXPLORE THE COMMUNITY",
          RED_R, RED_G, RED_B);
    label(r, sx, sy, 32, 709, "SEE ISSUES REPORTED BY STUDENTS",
          115, 100, 108);

    rounded(r, sx, sy, 16, 765, 388, 38, 10,
            242, 232, 235);

    label(r, sx, sy, 35, 778, "ADMIN DASHBOARD",
          RED_R, RED_G, RED_B);
}

/* =========================================================
   REPORT FORM
   ========================================================= */

static void draw_report_screen(SDL_Renderer *r, float sx, float sy,
                               bool keyboard_visible,
                               ActiveField active)
{
    page_background(r, sx, sy);

    rect(r, sx, sy, 0, 0, 420, 150, RED_R, RED_G, RED_B);
    rect(r, sx, sy, 0, 0, 6, 150, 190, 91, 116);

    label(r, sx, sy, 25, 55, "< BACK", 255, 255, 255);
    label(r, sx, sy, 25, 105, "CREATE A POST", 255, 255, 255);

    if (keyboard_visible) {
        done_button(r, sx, sy);

        shadow_card(r, sx, sy, 16, 170, 388, 340, 15);

        label(r, sx, sy, 32, 190, "TELL YOUR COMMUNITY",
              RED_R, RED_G, RED_B);

        label(r, sx, sy, 32, 220, "WHAT HAPPENED?",
              125, 105, 112);

        field(r, sx, sy, 250, 55, "PROBLEM TITLE",
              title, active == FIELD_TITLE);

        field(r, sx, sy, 350, 55, "CAMPUS LOCATION",
              location, active == FIELD_LOCATION);

        field(r, sx, sy, 450, 55, "DESCRIPTION",
              description, active == FIELD_DESCRIPTION);

        label(r, sx, sy, 25, 530,
              "FINISH TYPING AND TAP DONE",
              125, 110, 116);
        return;
    }

    shadow_card(r, sx, sy, 16, 170, 388, 620, 15);

    label(r, sx, sy, 32, 190, "TELL YOUR COMMUNITY",
          RED_R, RED_G, RED_B);
    label(r, sx, sy, 32, 220, "A FEW DETAILS WILL HELP US.",
          125, 105, 112);

    field(r, sx, sy, 250, 55, "PROBLEM TITLE",
          title, active == FIELD_TITLE);

    field(r, sx, sy, 350, 55, "CAMPUS LOCATION",
          location, active == FIELD_LOCATION);

    field(r, sx, sy, 450, 110, "DESCRIPTION",
          description, active == FIELD_DESCRIPTION);

    label(r, sx, sy, 25, 590, "CATEGORY",
          105, 90, 97);

    rounded(r, sx, sy, 20, 620, 380, 55, 12,
            249, 245, 247);

    label(r, sx, sy, 35, 640, categories[category],
          RED_R, RED_G, RED_B);
    label(r, sx, sy, 365, 640, "V", 145, 120, 130);

    label(r, sx, sy, 25, 678, "URGENCY",
          105, 90, 97);

    rounded(r, sx, sy, 20, 700, 380, 55, 12,
            249, 245, 247);

    Uint8 cr, cg, cb;
    severity_color(severity, &cr, &cg, &cb);

    label(r, sx, sy, 35, 720, severities[severity], cr, cg, cb);
    label(r, sx, sy, 365, 720, "V", 145, 120, 130);

    if (error_message[0])
        label(r, sx, sy, 25, 775, error_message, 190, 35, 45);

    rounded(r, sx, sy, 20, 790, 380, 75, 14,
            RED_R, RED_G, RED_B);

    label(r, sx, sy, 140, 818, "SHARE REPORT",
          255, 255, 255);
}

/* =========================================================
   COMMUNITY FEED
   ========================================================= */

static void draw_incidents(SDL_Renderer *r, float sx, float sy,
                           int filter, float scroll,
                           bool keyboard_visible, ActiveField active)
{
    size_t count = filtered_count(filter, search_query);
    char summary[96];

    page_background(r, sx, sy);
    header(r, sx, sy, "CAMPUS COMMUNITY",
           "SEE WHAT IS HAPPENING AROUND YOU");

    if (keyboard_visible && active == FIELD_SEARCH)
        done_button(r, sx, sy);

    chip(r, sx, sy, 16, 170, 190, "ALL", filter == -1);
    chip(r, sx, sy, 211, 170, 193, "FACILITIES", filter == 0);
    chip(r, sx, sy, 16, 210, 190, "CLEANLINESS", filter == 1);
    chip(r, sx, sy, 211, 210, 193, "SAFETY", filter == 2);
    chip(r, sx, sy, 16, 250, 190, "INTERNET", filter == 3);
    chip(r, sx, sy, 211, 250, 193, "OTHER", filter == 4);

    rounded(r, sx, sy, 16, 294, 388, 42, 12,
            active == FIELD_SEARCH ? 255 : 242,
            active == FIELD_SEARCH ? 255 : 239,
            active == FIELD_SEARCH ? 255 : 241);

    label(r, sx, sy, 30, 307,
          search_query[0] ? search_query : "SEARCH COMMUNITY POSTS",
          search_query[0] ? 60 : 145,
          search_query[0] ? 45 : 135,
          search_query[0] ? 55 : 140);

    if (report_count == 0) {
        shadow_card(r, sx, sy, 18, 355, 384, 170, 15);

        label(r, sx, sy, 38, 390, "YOUR COMMUNITY STARTS HERE",
              RED_R, RED_G, RED_B);
        label(r, sx, sy, 38, 430, "No posts have been shared yet.",
              90, 80, 85);
        label(r, sx, sy, 38, 465, "Be the first to speak up.",
              115, 105, 110);

        button(r, sx, sy, 20, 570, 380, 75,
               "SHARE A CAMPUS ISSUE", true);
        return;
    }

    snprintf(summary, sizeof(summary), "%u POSTS IN YOUR COMMUNITY",
             (unsigned)count);

    label(r, sx, sy, 22, 340, summary,
          RED_R, RED_G, RED_B);

    if (!count) {
        shadow_card(r, sx, sy, 18, 380, 384, 150, 15);

        label(r, sx, sy, 38, 420, "NO MATCHING POSTS",
              RED_R, RED_G, RED_B);
        label(r, sx, sy, 38, 465,
              "Try another search or category.",
              90, 80, 85);
        return;
    }

    for (size_t row = 0; row < count; row++) {
        size_t index = filtered_index(row, filter, search_query);
        float y = 365 + row * 125.0f - scroll;

        if (index == (size_t)-1 || y < 350 || y > 810)
            continue;

        ReportRecord *item = &reports[index];

        char meta[128];
        char detail[80];
        char confirmation[40];

        Uint8 cr, cg, cb;
        Uint8 sr, sg, sb;

        severity_color(item->severity, &cr, &cg, &cb);
        status_color(item->status, &sr, &sg, &sb);

        snprintf(meta, sizeof(meta), "%s / %s",
                 item->category >= 0 && item->category < 5
                    ? categories[item->category] : "Other",
                 item->severity >= 0 && item->severity < 4
                    ? severities[item->severity] : "Medium");

        snprintf(detail, sizeof(detail), "%.24s - %.32s",
                 item->location, item->description);

        snprintf(confirmation, sizeof(confirmation),
                 "CONFIRMED %d", item->confirmations);

        shadow_card(r, sx, sy, 18, y, 384, 108, 13);

        rounded(r, sx, sy, 18, y, 5, 108, 2, cr, cg, cb);

        label(r, sx, sy, 34, y + 10,
              item->title, 65, 30, 42);

        label(r, sx, sy, 34, y + 34,
              meta, cr, cg, cb);

        rounded(r, sx, sy, 270, y + 34, 116, 23, 7,
                item->status == 2 ? 232 : 249,
                item->status == 2 ? 245 : 239,
                item->status == 2 ? 237 : 242);

        label(r, sx, sy, 278, y + 40,
              status_name(item->status), sr, sg, sb);

        line(r, sx, sy, 34, y + 68, 350, 237, 229, 232);

        label(r, sx, sy, 34, y + 76,
              detail, 100, 90, 95);

        label(r, sx, sy, 300, y + 76,
              confirmation, RED_R, RED_G, RED_B);
    }
}

/* =========================================================
   REPORT DETAILS
   ========================================================= */

static void draw_detail(SDL_Renderer *r, float sx, float sy,
                        size_t selected)
{
    char confirmation[64];

    if (selected >= report_count) return;

    ReportRecord *item = &reports[selected];

    page_background(r, sx, sy);
    header(r, sx, sy, "POST DETAILS",
           "COMMUNITY ISSUE");

    shadow_card(r, sx, sy, 18, 180, 384, 610, 15);

    label(r, sx, sy, 34, 215, "SHARED WITH THE COMMUNITY",
          135, 112, 119);

    label(r, sx, sy, 34, 250, item->title,
          RED_R, RED_G, RED_B);

    line(r, sx, sy, 34, 290, 350, 237, 229, 232);

    rounded(r, sx, sy, 30, 310, 170, 86, 12,
            249, 245, 247);

    label(r, sx, sy, 44, 322, "CATEGORY",
          135, 112, 119);

    label(r, sx, sy, 44, 355,
          item->category >= 0 && item->category < 5
              ? categories[item->category] : "Other",
          65, 45, 50);

    rounded(r, sx, sy, 211, 310, 173, 86, 12,
            249, 245, 247);

    label(r, sx, sy, 225, 322, "URGENCY",
          135, 112, 119);

    Uint8 cr, cg, cb;
    severity_color(item->severity, &cr, &cg, &cb);

    label(r, sx, sy, 225, 355,
          item->severity >= 0 && item->severity < 4
              ? severities[item->severity] : "Medium",
          cr, cg, cb);

    label(r, sx, sy, 34, 420, "CAMPUS LOCATION",
          135, 112, 119);

    label(r, sx, sy, 34, 453, item->location,
          65, 45, 50);

    line(r, sx, sy, 34, 490, 350, 237, 229, 232);

    label(r, sx, sy, 34, 520, "THE DETAILS",
          135, 112, 119);

    /*
       Word-aware wrapping. Never split a word or UTF-8 character
       at an arbitrary byte position.
    */

    char wrapped[6][100] = {{0}};
    const char *source = item->description;

    int line_index = 0;
    int line_length = 0;

    while (*source && line_index < 5) {
        while (*source == ' ' || *source == '\n' || *source == '\r')
            source++;

        if (!*source) break;

        const char *word_start = source;
        size_t word_length = 0;

        while (source[word_length] &&
               source[word_length] != ' ' &&
               source[word_length] != '\n' &&
               source[word_length] != '\r')
            word_length++;

        if (word_length >= sizeof(wrapped[0]))
            word_length = sizeof(wrapped[0]) - 1;

        if (line_length > 0 &&
            line_length + 1 + (int)word_length >= 42) {
            line_index++;
            line_length = 0;

            if (line_index >= 5) break;
        }

        if (line_length > 0) {
            strcat(wrapped[line_index], " ");
            line_length++;
        }

        size_t remaining = sizeof(wrapped[line_index]) -
                           strlen(wrapped[line_index]) - 1;

        size_t copy_length = word_length < remaining
                           ? word_length : remaining;

        strncat(wrapped[line_index], word_start, copy_length);
        line_length += (int)copy_length;

        source += word_length;
    }

    for (int i = 0; i < 5; i++) {
        if (wrapped[i][0])
            label(r, sx, sy, 34, 552 + i * 27,
                  wrapped[i], 65, 45, 50);
    }

    line(r, sx, sy, 30, 695, 354, 237, 229, 232);

    label(r, sx, sy, 34, 708, "COMMUNITY STATUS",
          135, 112, 119);

    Uint8 sr, sg, sb;
    status_color(item->status, &sr, &sg, &sb);

    rounded(r, sx, sy, 30, 735, 170, 38, 9,
            item->status == 2 ? 235 : 249,
            item->status == 2 ? 246 : 245,
            item->status == 2 ? 239 : 247);

    label(r, sx, sy, 42, 743,
          status_name(item->status), sr, sg, sb);

    rounded(r, sx, sy, 220, 720, 165, 48, 10,
            RED_R, RED_G, RED_B);

    label(r, sx, sy, 260, 737, "UPDATE", 255, 255, 255);

    snprintf(confirmation, sizeof(confirmation),
             "SAME ISSUE: %d  + CONFIRM", item->confirmations);

    rounded(r, sx, sy, 24, 775, 372, 32, 8,
            RED_R, RED_G, RED_B);

    label(r, sx, sy, 45, 783,
          confirmation, 255, 255, 255);
}

/* =========================================================
   SUBMISSION CONFIRMATION
   ========================================================= */

static void draw_confirmation(SDL_Renderer *r, float sx, float sy)
{
    page_background(r, sx, sy);

    rect(r, sx, sy, 0, 0, 420, 225, RED_R, RED_G, RED_B);
    rect(r, sx, sy, 0, 0, 6, 225, 190, 91, 116);

    label(r, sx, sy, 24, 55, "PULSEMAP",
          255, 255, 255);

    label(r, sx, sy, 24, 112, "YOU SPOKE UP.",
          255, 255, 255);

    label(r, sx, sy, 24, 155,
          "THANK YOU FOR HELPING CAMPUS.",
          239, 211, 220);

    shadow_card(r, sx, sy, 20, 275, 380, 150, 15);

    rounded(r, sx, sy, 40, 300, 42, 42, 21,
            232, 245, 237);

    label(r, sx, sy, 52, 310, "1", 38, 135, 83);

    label(r, sx, sy, 40, 360,
          "YOUR REPORT HAS BEEN RECEIVED.",
          RED_R, RED_G, RED_B);

    label(r, sx, sy, 40, 390,
          "THANK YOU FOR MAKING A DIFFERENCE.",
          75, 75, 75);

    button(r, sx, sy, 20, 470, 380, 80,
           "RETURN TO HOME", true);

    button(r, sx, sy, 20, 570, 380, 80,
           "EXPLORE COMMUNITY", false);
}

/* =========================================================
   ADMIN DASHBOARD
   ========================================================= */

static void draw_admin(SDL_Renderer *r, float sx, float sy)
{
    char number[32];
    char status_line[96];

    page_background(r, sx, sy);
    header(r, sx, sy, "ADMIN DASHBOARD",
           "CAMPUS REPORT MANAGEMENT");

    shadow_card(r, sx, sy, 16, 175, 388, 150, 15);

    label(r, sx, sy, 32, 195, "CAMPUS OVERVIEW",
          RED_R, RED_G, RED_B);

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

    shadow_card(r, sx, sy, 16, 340, 388, 75, 13);

    label(r, sx, sy, 32, 357, "ACCOUNTABILITY INDEX",
          RED_R, RED_G, RED_B);

    snprintf(number, sizeof(number), "%d%%", resolution_rate());

    label(r, sx, sy, 32, 382, number,
          RED_R, RED_G, RED_B);

    label(r, sx, sy, 105, 382,
          "RESOLUTION RATE", 100, 90, 95);

    label(r, sx, sy, 22, 435,
          "RECENT REPORTS - TAP TO MANAGE",
          RED_R, RED_G, RED_B);

    if (!report_count) {
        shadow_card(r, sx, sy, 18, 475, 384, 110, 13);

        label(r, sx, sy, 38, 510,
              "NO REPORTS YET", RED_R, RED_G, RED_B);

        label(r, sx, sy, 38, 545,
              "New reports will appear here.",
              90, 80, 85);
    } else {
        size_t visible = report_count < 4 ? report_count : 4;

        for (size_t row = 0; row < visible; row++) {
            size_t index = report_count - 1 - row;
            float y = 465 + row * 85.0f;

            shadow_card(r, sx, sy, 18, y, 384, 75, 11);

            rounded(r, sx, sy, 18, y, 4, 75, 2,
                    RED_R, RED_G, RED_B);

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
          "PULSEMAP LOCAL ADMIN", 130, 110, 115);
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

    AppScreen screen = SCREEN_DASHBOARD;
    ActiveField active = FIELD_NONE;

    float incidents_scroll = 0;
    int incident_filter = -1;

    size_t selected_report = 0;
    bool detail_from_admin = false;

    bool finger_down = false;
    bool finger_moved = false;

    float finger_last_y = 0;
    float finger_start_x = 0;
    float finger_start_y = 0;

    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }

    if (!initialize_text_engine()) {
        SDL_Log("Roboto initialization failed. Check APK assets/fonts/Roboto.ttf");
        SDL_Quit();
        return 1;
    }

    load_reports();

    if (!SDL_CreateWindowAndRenderer(
            "PulseMap", SCREEN_W, SCREEN_H,
            SDL_WINDOW_FULLSCREEN, &window, &renderer)) {
        SDL_Log("Window creation failed: %s", SDL_GetError());
        shutdown_text_engine();
        SDL_Quit();
        return 1;
    }

    while (running) {
        int output_w = SCREEN_W;
        int output_h = SCREEN_H;
        int window_w = SCREEN_W;
        int window_h = SCREEN_H;

        SDL_GetRenderOutputSize(renderer, &output_w, &output_h);
        SDL_GetWindowSize(window, &window_w, &window_h);

        if (window_w <= 0) window_w = SCREEN_W;
        if (window_h <= 0) window_h = SCREEN_H;

        float sx = output_w / (float)SCREEN_W;
        float sy = output_h / (float)SCREEN_H;

        ui_scale = sx < sy ? sx : sy;
        keyboard_visible = SDL_ScreenKeyboardShown(window);

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
                continue;
            }

            if (event.type == SDL_EVENT_TEXT_INPUT &&
                active != FIELD_NONE) {
                process_text_input(active, event.text.text);
                continue;
            }

            if (event.type == SDL_EVENT_KEY_DOWN &&
                event.key.key == SDLK_BACKSPACE &&
                active != FIELD_NONE) {
                char *buffer = active_buffer(active);
                if (buffer) remove_last_character(buffer);
                continue;
            }

            if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                screen == SCREEN_INCIDENTS) {
                incidents_scroll -= event.wheel.y * 65.0f;

                float max_scroll =
                    max_incident_scroll(incident_filter, search_query);

                if (incidents_scroll < 0)
                    incidents_scroll = 0;

                if (incidents_scroll > max_scroll)
                    incidents_scroll = max_scroll;

                continue;
            }

            if (event.type == SDL_EVENT_FINGER_DOWN) {
                finger_down = true;
                finger_moved = false;

                finger_start_x = event.tfinger.x * SCREEN_W;
                finger_start_y = event.tfinger.y * SCREEN_H;
                finger_last_y = finger_start_y;

                continue;
            }

            if (event.type == SDL_EVENT_FINGER_MOTION &&
                finger_down) {
                float current_x = event.tfinger.x * SCREEN_W;
                float current_y = event.tfinger.y * SCREEN_H;

                float dx = current_x - finger_start_x;
                float dy = current_y - finger_start_y;

                if (!finger_moved && dx * dx + dy * dy > 100)
                    finger_moved = true;

                if (finger_moved &&
                    screen == SCREEN_INCIDENTS &&
                    finger_start_y < 810) {
                    incidents_scroll -= current_y - finger_last_y;

                    float max_scroll =
                        max_incident_scroll(incident_filter, search_query);

                    if (incidents_scroll < 0)
                        incidents_scroll = 0;

                    if (incidents_scroll > max_scroll)
                        incidents_scroll = max_scroll;
                }

                finger_last_y = current_y;
                continue;
            }

            float tx = -1;
            float ty = -1;

            if (event.type == SDL_EVENT_FINGER_UP && finger_down) {
                if (!finger_moved) {
                    tx = event.tfinger.x * SCREEN_W;
                    ty = event.tfinger.y * SCREEN_H;
                }

                finger_down = false;
                finger_moved = false;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                continue;
            }

            if (tx < 0 || ty < 0)
                continue;

            /* BOTTOM NAVIGATION */
            if ((screen == SCREEN_DASHBOARD ||
                 screen == SCREEN_INCIDENTS ||
                 screen == SCREEN_DETAIL) &&
                ty >= 815) {
                if (tx < 140) {
                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;
                } else if (tx < 280) {
                    stop_text_input(window, &active);
                    incidents_scroll = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';
                    screen = SCREEN_INCIDENTS;
                } else {
                    stop_text_input(window, &active);
                    clear_report();
                    screen = SCREEN_REPORT;
                }

                continue;
            }

            /* DASHBOARD */
            if (screen == SCREEN_DASHBOARD) {
                if (ty >= 421 && ty <= 537 &&
                    tx >= 16 && tx <= 404) {
                    clear_report();
                    screen = SCREEN_REPORT;
                } else if (ty >= 552 && ty <= 641 &&
                           tx >= 16 && tx <= 404) {
                    incidents_scroll = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';
                    screen = SCREEN_INCIDENTS;
                } else if (ty >= 656 && ty <= 744 &&
                           tx >= 16 && tx <= 404) {
                    incidents_scroll = 0;
                    incident_filter = -1;
                    search_query[0] = '\0';
                    screen = SCREEN_INCIDENTS;
                } else if (ty >= 765 && ty <= 805 &&
                           tx >= 16 && tx <= 404) {
                    stop_text_input(window, &active);
                    screen = SCREEN_ADMIN;
                }
            }

            /* REPORT FORM */
            else if (screen == SCREEN_REPORT) {
                if (ty >= 40 && ty <= 100 &&
                    tx >= 20 && tx <= 150) {
                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;
                    continue;
                }

                if (keyboard_visible &&
                    ty >= 30 && ty <= 90 &&
                    tx >= 315 && tx <= 405) {
                    stop_text_input(window, &active);
                    continue;
                }

                if (keyboard_visible) {
                    if (ty >= 250 && ty <= 325)
                        activate_field(window, &active, FIELD_TITLE);
                    else if (ty >= 350 && ty <= 425)
                        activate_field(window, &active, FIELD_LOCATION);
                    else if (ty >= 450 && ty <= 510)
                        activate_field(window, &active, FIELD_DESCRIPTION);
                } else {
                    if (ty >= 250 && ty <= 325)
                        activate_field(window, &active, FIELD_TITLE);
                    else if (ty >= 350 && ty <= 425)
                        activate_field(window, &active, FIELD_LOCATION);
                    else if (ty >= 450 && ty <= 590)
                        activate_field(window, &active, FIELD_DESCRIPTION);
                    else if (ty >= 620 && ty <= 680) {
                        stop_text_input(window, &active);
                        category = (category + 1) % 5;
                    } else if (ty >= 700 && ty <= 760) {
                        stop_text_input(window, &active);
                        severity = (severity + 1) % 4;
                    } else if (ty >= 790 && ty <= 865) {
                        stop_text_input(window, &active);
                        submit_report(&screen);
                    }
                }
            }

            /* COMMUNITY FEED */
            else if (screen == SCREEN_INCIDENTS) {
                if (keyboard_visible &&
                    ty >= 30 && ty <= 90 &&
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
                    incidents_scroll = 0;
                } else if (ty >= 170 && ty <= 207) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = -1;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 0;

                    incidents_scroll = 0;
                } else if (ty >= 210 && ty <= 247) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = 1;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 2;

                    incidents_scroll = 0;
                } else if (ty >= 250 && ty <= 287) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206)
                        incident_filter = 3;
                    else if (tx >= 211 && tx <= 404)
                        incident_filter = 4;

                    incidents_scroll = 0;
                } else if (report_count == 0 &&
                           ty >= 570 && ty <= 645) {
                    clear_report();
                    screen = SCREEN_REPORT;
                } else if (filtered_count(incident_filter, search_query) > 0 &&
                           ty >= 355 && ty <= 810) {
                    float content_y = ty - 365 + incidents_scroll;

                    if (content_y >= 0) {
                        size_t row = (size_t)(content_y / 125);

                        size_t index =
                            filtered_index(row, incident_filter,
                                           search_query);

                        float within_row =
                            content_y - (float)row * 125;

                        if (within_row <= 108 &&
                            index != (size_t)-1) {
                            stop_text_input(window, &active);
                            selected_report = index;
                            detail_from_admin = false;
                            screen = SCREEN_DETAIL;
                        }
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
                            reports[selected_report].confirmations =
                                previous;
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

        keyboard_visible = SDL_ScreenKeyboardShown(window);

        /* RENDER */
        set_color(renderer, BG_R, BG_G, BG_B);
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
        }

        if (screen == SCREEN_DASHBOARD ||
            screen == SCREEN_INCIDENTS ||
            screen == SCREEN_DETAIL) {
            bottom_nav(renderer, sx, sy, screen);
        }

        SDL_RenderPresent(renderer);
    }

    SDL_StopTextInput(window);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);

    shutdown_text_engine();

    SDL_Quit();

    return 0;
}
