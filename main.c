
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>

#define SCREEN_W 420
#define SCREEN_H 900

#define RED_R 127
#define RED_G 23
#define RED_B 52

#define WHITE_R 255
#define WHITE_G 255
#define WHITE_B 255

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

#define MAX_REPORTS 100
#define REPORT_FILE_NAME "reports.dat"

static ReportRecord reports[MAX_REPORTS];
static size_t report_count = 0;

typedef enum {
    FIELD_NONE = -1,
    FIELD_TITLE,
    FIELD_LOCATION,
    FIELD_DESCRIPTION,
    FIELD_SEARCH
} ActiveField;

static char title[96] = "";
static char location[96] = "";
static char description[256] = "";
static char search_query[96] = "";

static const char *categories[] = {
    "Facilities",
    "Cleanliness",
    "Safety",
    "Internet",
    "Other"
};

static const char *severities[] = {
    "Low",
    "Medium",
    "High",
    "Critical"
};

static int category = 0;
static int severity = 1;

static char error_message[100] = "";

/* ---------------------------------------------------------
   DRAWING HELPERS
   --------------------------------------------------------- */

static void draw_rect(SDL_Renderer *renderer,
                      float x, float y,
                      float w, float h,
                      Uint8 red, Uint8 green, Uint8 blue)
{
    SDL_FRect rect = {x, y, w, h};

    SDL_SetRenderDrawColor(renderer, red, green, blue, 255);
    SDL_RenderFillRect(renderer, &rect);
}

static float ui_scale = 1.0f;

static void draw_text(SDL_Renderer *renderer,
                      float x, float y,
                      const char *text,
                      Uint8 red, Uint8 green, Uint8 blue)
{
    static const unsigned char font[36][7] = {
        {14,17,17,31,17,17,17},
        {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14},
        {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31},
        {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15},
        {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14},
        {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17},
        {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},
        {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13},
        {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},
        {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10},
        {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},
        {31,1,2,4,8,16,31},

        {14,17,19,21,25,17,14},
        {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2},
        {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},
        {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}
    };

    float scale = 2.0f * ui_scale;
    float available = (420.0f - x / ui_scale - 12.0f) * ui_scale;
    size_t length = strlen(text);

    if (length > 0 && length * 6.0f * scale > available) {
        scale = available / (length * 6.0f);
    }

    if (scale < 1.25f * ui_scale) {
        scale = 1.25f * ui_scale;
    }

    SDL_SetRenderDrawColor(renderer, red, green, blue, 255);

    float cursor = x;

    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        unsigned char upper = (unsigned char)toupper(c);
        const unsigned char *glyph = NULL;

        if (upper >= 'A' && upper <= 'Z') {
            glyph = font[upper - 'A'];
        }
        else if (upper >= '0' && upper <= '9') {
            glyph = font[26 + upper - '0'];
        }

        if (glyph != NULL) {
            for (int row = 0; row < 7; row++) {
                for (int col = 0; col < 5; col++) {
                    if (glyph[row] & (1 << (4 - col))) {
                        SDL_FRect pixel = {
                            cursor + col * scale,
                            y + row * scale,
                            scale,
                            scale
                        };

                        SDL_RenderFillRect(renderer, &pixel);
                    }
                }
            }
        }
        else {
            int row = 6;
            int col = 2;

            if (c == '-') row = 3;
            else if (c == ':') row = 2;
            else if (c == '/') {
                row = 3;
                col = 3;
            }
            else if (c == '<') {
                row = 3;
                col = 1;
            }
            else if (c == '>') {
                row = 3;
                col = 3;
            }
            else if (c == '\'') {
                row = 0;
                col = 2;
            }
            else if (c == ' ') {
                cursor += 6 * scale;
                continue;
            }

            SDL_FRect pixel = {
                cursor + col * scale,
                y + row * scale,
                scale,
                scale
            };

            SDL_RenderFillRect(renderer, &pixel);
        }

        cursor += 6 * scale;
    }
}

static void draw_field(SDL_Renderer *renderer,
                       float sx, float sy,
                       float y, float h,
                       const char *label,
                       const char *value,
                       bool active)
{
    draw_text(renderer, 25 * sx, (y - 20) * sy,
              label, 70, 70, 70);

    draw_rect(renderer, 20 * sx, y * sy,
              380 * sx, h * sy,
              active ? 255 : 248,
              active ? 245 : 243,
              active ? 247 : 245);

    if (value[0] != '\0') {
        draw_text(renderer, 35 * sx, (y + 22) * sy,
                  value, 45, 45, 45);
    }
    else {
        draw_text(renderer, 35 * sx, (y + 22) * sy,
                  "Tap to type...", 145, 145, 145);
    }
}

static void draw_button(SDL_Renderer *renderer,
                        float sx, float sy,
                        float y,
                        const char *label)
{
    draw_rect(renderer, 20 * sx, y * sy,
              380 * sx, 75 * sy,
              RED_R, RED_G, RED_B);

    /* Center the button label horizontally. */
    int text_width = (int)strlen(label) * 10;
    float text_x = 20.0f + (380.0f - (float)text_width) / 2.0f;

    draw_text(renderer, text_x * sx, (y + 32) * sy,
              label, 255, 255, 255);
}

static void draw_done_button(SDL_Renderer *renderer,
                             float sx, float sy)
{
    draw_rect(renderer, 325 * sx, 35 * sy,
              75 * sx, 45 * sy,
              255, 255, 255);

    draw_text(renderer, 342 * sx, 52 * sy,
              "DONE", RED_R, RED_G, RED_B);
}

static void draw_bottom_nav(SDL_Renderer *renderer,
                            float sx, float sy,
                            AppScreen screen)
{
    int active_tab = 0;

    if (screen == SCREEN_INCIDENTS || screen == SCREEN_DETAIL) {
        active_tab = 1;
    }

    draw_rect(renderer, 0, 815 * sy, 420 * sx, 85 * sy,
              255, 255, 255);

    draw_rect(renderer, 0, 815 * sy, 420 * sx, 2 * sy,
              230, 220, 224);

    for (int i = 0; i < 3; ++i) {
        float x = (float)i * 140.0f;

        if (i == active_tab) {
            draw_rect(renderer, (x + 8) * sx, 828 * sy,
                      124 * sx, 58 * sy, 248, 243, 245);

            draw_rect(renderer, (x + 48) * sx, 828 * sy,
                      44 * sx, 3 * sy, RED_R, RED_G, RED_B);
        }

        const char *label = (i == 0) ? "HOME" :
                            (i == 1) ? "ISSUES" : "REPORT";

        Uint8 r = (i == active_tab) ? RED_R : 115;
        Uint8 g = (i == active_tab) ? RED_G : 105;
        Uint8 b = (i == active_tab) ? RED_B : 112;

        draw_text(renderer, (x + 43) * sx, 854 * sy,
                  label, r, g, b);
    }
}

/* ---------------------------------------------------------
   INPUT HELPERS
   --------------------------------------------------------- */

static char *get_active_buffer(ActiveField field)
{
    switch (field) {
        case FIELD_TITLE: return title;
        case FIELD_LOCATION: return location;
        case FIELD_DESCRIPTION: return description;
        case FIELD_SEARCH: return search_query;
        default: return NULL;
    }
}

static size_t get_active_capacity(ActiveField field)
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
    char *buffer = get_active_buffer(field);
    size_t capacity = get_active_capacity(field);

    if (buffer == NULL || input == NULL || capacity == 0) return;

    size_t current_length = strlen(buffer);
    size_t incoming_length = strlen(input);

    if (incoming_length == 0 || current_length >= capacity) return;

    if (incoming_length > capacity - current_length - 1) return;

    memcpy(buffer + current_length, input, incoming_length + 1);
}

static void remove_last_character(char *buffer)
{
    size_t length = strlen(buffer);

    if (length == 0) return;

    length--;

    while (length > 0 &&
           ((unsigned char)buffer[length] & 0xC0) == 0x80) {
        length--;
    }

    buffer[length] = '\0';
}

static void stop_text_input(SDL_Window *window,
                            ActiveField *active)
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
    if (*active == next) return;

    if (*active == FIELD_NONE) {
        SDL_StartTextInput(window);
    }

    *active = next;
}

/* ---------------------------------------------------------
   REPORT HELPERS
   --------------------------------------------------------- */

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
    char path[1024];
    char temporary_path[1060];
    FILE *file;
    bool success = false;

    if (directory == NULL) return false;

    if (snprintf(path, sizeof(path), "%s%s", directory,
                 REPORT_FILE_NAME) >= (int)sizeof(path)) {
        SDL_free(directory);
        return false;
    }

    if (snprintf(temporary_path, sizeof(temporary_path),
                 "%s.tmp", path) >= (int)sizeof(temporary_path)) {
        SDL_free(directory);
        return false;
    }

    file = fopen(temporary_path, "wb");

    if (file != NULL) {
        uint32_t count = (uint32_t)report_count;

        success =
            fwrite(&count, sizeof(count), 1, file) == 1 &&
            (count == 0 ||
             fwrite(reports, sizeof(ReportRecord), count, file) == count);

        if (success && fflush(file) != 0) {
            success = false;
        }

        if (fclose(file) != 0) {
            success = false;
        }

        if (success) {
            if (rename(temporary_path, path) != 0) {
                success = false;
            }
        }

        if (!success) {
            remove(temporary_path);
        }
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

    if (directory == NULL) return;

    if (snprintf(path, sizeof(path), "%s%s", directory,
                 REPORT_FILE_NAME) >= (int)sizeof(path)) {
        SDL_free(directory);
        return;
    }

    file = fopen(path, "rb");

    if (file != NULL) {
        if (fread(&count, sizeof(count), 1, file) == 1 &&
            count <= MAX_REPORTS) {

            long data_start = (long)sizeof(count);

            if (fseek(file, 0, SEEK_END) == 0) {
                long file_size = ftell(file);

                long current_size =
                    data_start + (long)count * (long)sizeof(ReportRecord);

                long previous_size =
                    data_start + (long)count * (long)sizeof(PreviousReportRecord);

                long legacy_size =
                    data_start + (long)count * (long)sizeof(LegacyReportRecord);

                if (file_size == current_size &&
                    fseek(file, data_start, SEEK_SET) == 0) {

                    if (count == 0 ||
                        fread(reports, sizeof(ReportRecord), count, file) == count) {
                        report_count = count;
                    }
                }
                else if (file_size == previous_size &&
                         fseek(file, data_start, SEEK_SET) == 0) {

                    for (uint32_t i = 0; i < count; ++i) {
                        PreviousReportRecord old_record;

                        if (fread(&old_record, sizeof(old_record), 1, file) != 1) {
                            break;
                        }

                        memset(&reports[i], 0, sizeof(reports[i]));

                        memcpy(reports[i].title, old_record.title,
                               sizeof(old_record.title));
                        memcpy(reports[i].location, old_record.location,
                               sizeof(old_record.location));
                        memcpy(reports[i].description, old_record.description,
                               sizeof(old_record.description));

                        reports[i].category = old_record.category;
                        reports[i].severity = old_record.severity;
                        reports[i].status = old_record.status;
                        reports[i].confirmations = 0;

                        report_count++;
                    }

                    if (report_count != count) {
                        report_count = 0;
                    }
                    else {
                        save_reports();
                    }
                }
                else if (file_size == legacy_size &&
                         fseek(file, data_start, SEEK_SET) == 0) {

                    for (uint32_t i = 0; i < count; ++i) {
                        LegacyReportRecord old_record;

                        if (fread(&old_record, sizeof(old_record), 1, file) != 1) {
                            break;
                        }

                        memset(&reports[i], 0, sizeof(reports[i]));

                        memcpy(reports[i].title, old_record.title,
                               sizeof(old_record.title));
                        memcpy(reports[i].location, old_record.location,
                               sizeof(old_record.location));
                        memcpy(reports[i].description, old_record.description,
                               sizeof(old_record.description));

                        reports[i].category = old_record.category;
                        reports[i].severity = old_record.severity;
                        reports[i].status = 0;
                        reports[i].confirmations = 0;

                        report_count++;
                    }

                    if (report_count != count) {
                        report_count = 0;
                    }
                    else {
                        save_reports();
                    }
                }
            }
        }

        fclose(file);
    }

    SDL_free(directory);
}

static bool has_non_whitespace(const char *text)
{
    while (*text != '\0') {
        if (!isspace((unsigned char)*text)) {
            return true;
        }

        text++;
    }

    return false;
}

static bool submit_report(AppScreen *screen)
{
    ReportRecord record;
    ReportRecord oldest_record;
    bool was_full = report_count >= MAX_REPORTS;

    if (!has_non_whitespace(title)) {
        snprintf(error_message, sizeof(error_message),
                 "Please enter a problem title.");
        return false;
    }

    if (!has_non_whitespace(location)) {
        snprintf(error_message, sizeof(error_message),
                 "Please enter a campus location.");
        return false;
    }

    if (!has_non_whitespace(description)) {
        snprintf(error_message, sizeof(error_message),
                 "Please describe the problem.");
        return false;
    }

    if (category < 0 || category >=
        (int)(sizeof(categories) / sizeof(categories[0]))) {
        snprintf(error_message, sizeof(error_message),
                 "Please select a valid category.");
        return false;
    }

    if (severity < 0 || severity >=
        (int)(sizeof(severities) / sizeof(severities[0]))) {
        snprintf(error_message, sizeof(error_message),
                 "Please select a valid severity.");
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

    if (was_full) {
        oldest_record = reports[0];

        memmove(&reports[0], &reports[1],
                (MAX_REPORTS - 1) * sizeof(ReportRecord));

        report_count--;
    }

    reports[report_count++] = record;

    if (!save_reports()) {
        report_count--;

        if (was_full) {
            memmove(&reports[1], &reports[0],
                    (MAX_REPORTS - 1) * sizeof(ReportRecord));

            reports[0] = oldest_record;
            report_count++;
        }

        snprintf(error_message, sizeof(error_message),
                 "Could not save report on this device.");

        return false;
    }

    error_message[0] = '\0';
    *screen = SCREEN_CONFIRMATION;

    return true;
}

/* ---------------------------------------------------------
   PROBLEM LIST FILTER HELPERS
   --------------------------------------------------------- */

static bool text_contains_case_insensitive(const char *text,
                                           const char *query)
{
    if (query == NULL || query[0] == '\0') return true;
    if (text == NULL || text[0] == '\0') return false;

    size_t query_length = strlen(query);
    size_t text_length = strlen(text);

    if (query_length > text_length) return false;

    for (size_t i = 0; i <= text_length - query_length; ++i) {
        size_t j = 0;

        while (j < query_length &&
               tolower((unsigned char)text[i + j]) ==
               tolower((unsigned char)query[j])) {
            ++j;
        }

        if (j == query_length) return true;
    }

    return false;
}

static bool report_matches_filter(const ReportRecord *report,
                                  int filter,
                                  const char *query)
{
    if (filter >= 0 && report->category != filter) return false;

    return text_contains_case_insensitive(report->title, query) ||
           text_contains_case_insensitive(report->location, query) ||
           text_contains_case_insensitive(report->description, query);
}

static size_t filtered_report_count(int filter, const char *query)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; ++i) {
        if (report_matches_filter(&reports[i], filter, query)) count++;
    }

    return count;
}

static size_t filtered_report_index(size_t row,
                                    int filter,
                                    const char *query)
{
    size_t visible = 0;

    for (size_t i = report_count; i > 0; --i) {
        size_t index = i - 1;

        if (report_matches_filter(&reports[index], filter, query)) {
            if (visible == row) return index;
            visible++;
        }
    }

    return (size_t)-1;
}

static float incidents_max_scroll(int filter, const char *query)
{
    size_t count = filtered_report_count(filter, query);
    float max_scroll = (float)count * 125.0f - 445.0f;

    return max_scroll > 0.0f ? max_scroll : 0.0f;
}

static const char *report_status_name(int status)
{
    switch (status) {
        case 1: return "UNDER REVIEW";
        case 2: return "RESOLVED";
        default: return "SUBMITTED";
    }
}

/* ---------------------------------------------------------
   ACCOUNTABILITY STATISTICS
   --------------------------------------------------------- */

static size_t submitted_report_count(void)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; ++i) {
        if (reports[i].status == 0) count++;
    }

    return count;
}

static size_t under_review_report_count(void)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; ++i) {
        if (reports[i].status == 1) count++;
    }

    return count;
}

static size_t resolved_report_count(void)
{
    size_t count = 0;

    for (size_t i = 0; i < report_count; ++i) {
        if (reports[i].status == 2) count++;
    }

    return count;
}

static int accountability_index(void)
{
    if (report_count == 0) return 0;

    return (int)((resolved_report_count() * 100) / report_count);
}

static void draw_filter_chip(SDL_Renderer *renderer,
                             float sx, float sy,
                             float x, float y, float w,
                             const char *label, bool active)
{
    if (active) {
        draw_rect(renderer, x * sx, y * sy, w * sx, 32 * sy,
                  RED_R, RED_G, RED_B);

        draw_text(renderer, (x + 12) * sx, (y + 12) * sy,
                  label, 255, 255, 255);
    }
    else {
        draw_rect(renderer, x * sx, y * sy, w * sx, 32 * sy,
                  248, 243, 245);

        draw_text(renderer, (x + 12) * sx, (y + 12) * sy,
                  label, 95, 75, 82);
    }
}

/* ---------------------------------------------------------
   MAIN APPLICATION
   --------------------------------------------------------- */

int main(int argc, char *argv[])
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event event;

    bool running = true;
    bool keyboard_visible = false;

    AppScreen screen = SCREEN_DASHBOARD;
    ActiveField active = FIELD_NONE;

    float incidents_scroll = 0.0f;
    int incident_filter = -1;

    size_t selected_report = 0;
bool detail_from_admin = false;

    bool finger_down = false;
    bool finger_moved = false;
    float finger_last_y = 0.0f;
    float finger_start_x = 0.0f;
    float finger_start_y = 0.0f;

    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }

    load_reports();

    if (!SDL_CreateWindowAndRenderer(
            "PulseMap",
            SCREEN_W,
            SCREEN_H,
            SDL_WINDOW_FULLSCREEN,
            &window,
            &renderer)) {

        SDL_Log("Window creation failed: %s", SDL_GetError());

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

        ui_scale = (sx < sy) ? sx : sy;

        keyboard_visible = SDL_ScreenKeyboardShown(window);

        /* -------------------------------------------------
           EVENT HANDLING
           ------------------------------------------------- */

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

                char *buffer = get_active_buffer(active);

                if (buffer != NULL) remove_last_character(buffer);

                continue;
            }

            if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                screen == SCREEN_INCIDENTS && report_count > 0) {

                incidents_scroll -= event.wheel.y * 65.0f;

                float max_scroll =
                    incidents_max_scroll(incident_filter, search_query);

                if (incidents_scroll < 0.0f) incidents_scroll = 0.0f;
                if (incidents_scroll > max_scroll) incidents_scroll = max_scroll;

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

            if (event.type == SDL_EVENT_FINGER_MOTION && finger_down) {
                float current_x = event.tfinger.x * SCREEN_W;
                float current_y = event.tfinger.y * SCREEN_H;
                float dx = current_x - finger_start_x;
                float dy = current_y - finger_start_y;

                if (!finger_moved && (dx * dx + dy * dy > 100.0f)) {
                    finger_moved = true;
                }

                if (finger_moved && screen == SCREEN_INCIDENTS &&
                    report_count > 0 && finger_start_y < 810.0f) {
                    incidents_scroll -= current_y - finger_last_y;

                    float max_scroll =
                        incidents_max_scroll(incident_filter, search_query);

                    if (incidents_scroll < 0.0f) incidents_scroll = 0.0f;
                    if (incidents_scroll > max_scroll) incidents_scroll = max_scroll;
                }

                finger_last_y = current_y;
                continue;
            }

            float tx = -1.0f;
            float ty = -1.0f;

            if (event.type == SDL_EVENT_FINGER_UP && finger_down) {
                if (!finger_moved) {
                    tx = event.tfinger.x * SCREEN_W;
                    ty = event.tfinger.y * SCREEN_H;
                }

                finger_down = false;
                finger_moved = false;
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                continue;
            }

            if (tx < 0 || ty < 0) continue;

            /* BOTTOM NAVIGATION */

            if ((screen == SCREEN_DASHBOARD ||
                 screen == SCREEN_INCIDENTS ||
                 screen == SCREEN_DETAIL) && ty >= 815.0f) {

                if (tx < 140.0f) {
                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;
                }
                else if (tx < 280.0f) {
                    stop_text_input(window, &active);

                    incidents_scroll = 0.0f;
                    incident_filter = -1;
                    search_query[0] = '\0';

                    screen = SCREEN_INCIDENTS;
                }
                else {
                    stop_text_input(window, &active);
                    clear_report();
                    screen = SCREEN_REPORT;
                }

                continue;
            }

            /* DASHBOARD */

            if (screen == SCREEN_DASHBOARD) {
                if (tx >= 16 && tx <= 404 &&
                    ty >= 555 && ty <= 645) {

                    clear_report();
                    screen = SCREEN_REPORT;
                }
                else if (tx >= 16 && tx <= 404 &&
                         ty >= 665 && ty <= 750) {

                    incidents_scroll = 0.0f;
                    incident_filter = -1;
                    search_query[0] = '\0';

                    screen = SCREEN_INCIDENTS;
                }
                else if (tx >= 16 && tx <= 404 &&
                         ty >= 765 && ty <= 805) {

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
                    if (ty >= 155 && ty <= 245) {
                        activate_field(window, &active, FIELD_TITLE);
                    }
                    else if (ty >= 250 && ty <= 345) {
                        activate_field(window, &active, FIELD_LOCATION);
                    }
                    else if (ty >= 350 && ty <= 485) {
                        activate_field(window, &active, FIELD_DESCRIPTION);
                    }
                }
                else {
                    if (ty >= 250 && ty <= 325) {
                        activate_field(window, &active, FIELD_TITLE);
                    }
                    else if (ty >= 350 && ty <= 425) {
                        activate_field(window, &active, FIELD_LOCATION);
                    }
                    else if (ty >= 450 && ty <= 590) {
                        activate_field(window, &active, FIELD_DESCRIPTION);
                    }
                    else if (ty >= 620 && ty <= 680) {
                        stop_text_input(window, &active);
                        category = (category + 1) % 5;
                    }
                    else if (ty >= 700 && ty <= 760) {
                        stop_text_input(window, &active);
                        severity = (severity + 1) % 4;
                    }
                    else if (ty >= 790 && ty <= 865) {
                        stop_text_input(window, &active);
                        submit_report(&screen);
                    }
                }
            }

            /* PROBLEM LIST */

            else if (screen == SCREEN_INCIDENTS) {
                if (keyboard_visible &&
                    ty >= 30 && ty <= 90 &&
                    tx >= 315 && tx <= 405) {

                    stop_text_input(window, &active);
                    continue;
                }
                else if (ty >= 294 && ty <= 336 &&
                         tx >= 16 && tx <= 404) {

                    activate_field(window, &active, FIELD_SEARCH);
                    incidents_scroll = 0.0f;
                }
                else if (ty >= 35 && ty <= 115 &&
                         tx >= 15 && tx <= 180) {

                    stop_text_input(window, &active);
                    screen = SCREEN_DASHBOARD;
                }
                else if (ty >= 170 && ty <= 207) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206) incident_filter = -1;
                    else if (tx >= 211 && tx <= 404) incident_filter = 0;

                    incidents_scroll = 0.0f;
                }
                else if (ty >= 210 && ty <= 247) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206) incident_filter = 1;
                    else if (tx >= 211 && tx <= 404) incident_filter = 2;

                    incidents_scroll = 0.0f;
                }
                else if (ty >= 250 && ty <= 287) {
                    stop_text_input(window, &active);

                    if (tx >= 16 && tx <= 206) incident_filter = 3;
                    else if (tx >= 211 && tx <= 404) incident_filter = 4;

                    incidents_scroll = 0.0f;
                }
                else if (report_count == 0 &&
                         ty >= 570 && ty <= 645) {

                    clear_report();
                    screen = SCREEN_REPORT;
                }
                else if (filtered_report_count(incident_filter, search_query) == 0 &&
                         report_count > 0 && ty >= 320 && ty <= 500) {
                    /* No matching reports. */
                }
                else if (filtered_report_count(incident_filter, search_query) > 0 &&
                         ty >= 355 && ty <= 810) {

                    float content_y = ty - 365.0f + incidents_scroll;

                    if (content_y >= 0.0f) {
                        size_t row = (size_t)(content_y / 125.0f);

                        size_t index =
                            filtered_report_index(row, incident_filter, search_query);

                        float within_row =
                            content_y - (float)row * 125.0f;

                        if (within_row <= 108.0f &&
                            index != (size_t)-1) {

                            stop_text_input(window, &active);
                            selected_report = index;
            detail_from_admin = false;
                            screen = SCREEN_DETAIL;
                        }
                    }
                }
            }

            /* REPORT DETAILS */

            else if (screen == SCREEN_DETAIL) {
                if (ty >= 35 && ty <= 115 &&
                    tx >= 15 && tx <= 180) {

                    screen = detail_from_admin ? SCREEN_ADMIN : SCREEN_INCIDENTS;
                }
                else if (selected_report < report_count &&
                         ty >= 700 && ty <= 765 &&
                         tx >= 18 && tx <= 402) {

                    int previous_status = reports[selected_report].status;

                    reports[selected_report].status =
                        (previous_status + 1) % 3;

                    if (!save_reports()) {
                        reports[selected_report].status = previous_status;
                    }
                }
                else if (selected_report < report_count &&
                         ty >= 770 && ty <= 810 &&
                         tx >= 18 && tx <= 402) {

                    int previous_count =
                        reports[selected_report].confirmations;

                    if (previous_count < 999999) {
                        reports[selected_report].confirmations++;

                        if (!save_reports()) {
                            reports[selected_report].confirmations =
                                previous_count;
                        }
                    }
                }
            }

            /* CONFIRMATION */

            else if (screen == SCREEN_CONFIRMATION) {
                if (ty >= 470 && ty <= 550) {
                    clear_report();
                    screen = SCREEN_DASHBOARD;
                }
                else if (ty >= 570 && ty <= 650) {
                    clear_report();

                    incidents_scroll = 0.0f;
                    incident_filter = -1;
                    search_query[0] = '\0';

                    screen = SCREEN_INCIDENTS;
                }
            }

            /* ADMIN DASHBOARD */

            else if (screen == SCREEN_ADMIN) {
                if (ty >= 35 && ty <= 115 &&
                    tx >= 15 && tx <= 180) {

                    screen = SCREEN_DASHBOARD;
                }
                else if (report_count > 0 &&
                         ty >= 465 && ty < 805) {

                    size_t row = (size_t)((ty - 465.0f) / 85.0f);
                    size_t visible_count =
                        report_count < 4 ? report_count : 4;

                    if (row < visible_count) {
                        selected_report = report_count - 1 - row;
            detail_from_admin = true;
                        screen = SCREEN_DETAIL;
                    }
                }
            }
        }

        keyboard_visible = SDL_ScreenKeyboardShown(window);

        /* -------------------------------------------------
           RENDERING
           ------------------------------------------------- */

        SDL_SetRenderDrawColor(renderer,
                               WHITE_R,
                               WHITE_G,
                               WHITE_B,
                               255);

        SDL_RenderClear(renderer);

        /* DASHBOARD */

        if (screen == SCREEN_DASHBOARD) {
            char score_text[48];
            char submitted_text[24];
            char review_text[24];
            char resolved_text[24];
            char rate_text[48];

            size_t submitted = submitted_report_count();
            size_t reviewing = under_review_report_count();
            size_t resolved = resolved_report_count();

            snprintf(score_text, sizeof(score_text),
                     "%d%%", accountability_index());

            snprintf(submitted_text, sizeof(submitted_text),
                     "%u", (unsigned)submitted);

            snprintf(review_text, sizeof(review_text),
                     "%u", (unsigned)reviewing);

            snprintf(resolved_text, sizeof(resolved_text),
                     "%u", (unsigned)resolved);

            snprintf(rate_text, sizeof(rate_text),
                     "%u REPORTS TRACKED",
                     (unsigned)report_count);

            /* DASHBOARD BACKGROUND */

            draw_rect(renderer, 0, 0, output_w, output_h,
                      249, 246, 247);

            /* BRAND HEADER */

            draw_rect(renderer, 0, 0, output_w, 220 * sy,
                      79, 16, 37);

            draw_rect(renderer, 0, 0, 7 * sx, 220 * sy,
                      190, 91, 116);

            draw_text(renderer, 25 * sx, 34 * sy,
                      "PULSEMAP", 255, 255, 255);

            draw_text(renderer, 25 * sx, 69 * sy,
                      "EAST DELTA UNIVERSITY",
                      239, 211, 220);

            draw_rect(renderer, 25 * sx, 104 * sy,
                      62 * sx, 4 * sy,
                      215, 147, 166);

            draw_text(renderer, 25 * sx, 130 * sy,
                      "YOUR CAMPUS. YOUR VOICE.",
                      255, 255, 255);

            draw_text(renderer, 25 * sx, 164 * sy,
                      "REPORT ISSUES. CREATE CHANGE.",
                      239, 211, 220);

            draw_rect(renderer, 25 * sx, 190 * sy,
                      174 * sx, 1.5f * sy,
                      145, 66, 87);

            /* ACCOUNTABILITY STATISTICS */

            draw_rect(renderer, 16 * sx, 238 * sy,
                      388 * sx, 143 * sy,
                      255, 255, 255);

            draw_rect(renderer, 16 * sx, 238 * sy,
                      388 * sx, 4 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 32 * sx, 258 * sy,
                      "CAMPUS OVERVIEW",
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 32 * sx, 286 * sy,
                      "LIVE ACCOUNTABILITY STATUS",
                      130, 112, 118);

            draw_text(renderer, 55 * sx, 319 * sy,
                      submitted_text,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 30 * sx, 348 * sy,
                      "SUBMITTED", 100, 85, 91);

            draw_text(renderer, 185 * sx, 319 * sy,
                      review_text, 190, 130, 43);

            draw_text(renderer, 154 * sx, 348 * sy,
                      "IN REVIEW", 100, 85, 91);

            draw_text(renderer, 320 * sx, 319 * sy,
                      resolved_text, 40, 139, 91);

            draw_text(renderer, 294 * sx, 348 * sy,
                      "RESOLVED", 100, 85, 91);

            draw_rect(renderer, 32 * sx, 370 * sy,
                      354 * sx, 1.5f * sy,
                      235, 224, 228);

            /* CAMPUS PROBLEM RADAR */

            draw_rect(renderer, 16 * sx, 399 * sy,
                      388 * sx, 132 * sy,
                      255, 255, 255);

            draw_rect(renderer, 16 * sx, 399 * sy,
                      6 * sx, 132 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 34 * sx, 419 * sy,
                      "CAMPUS PROBLEM RADAR",
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 34 * sx, 454 * sy,
                      "ACCOUNTABILITY INDEX",
                      75, 65, 70);

            draw_text(renderer, 34 * sx, 486 * sy,
                      score_text,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 104 * sx, 486 * sy,
                      "RESOLUTION RATE",
                      115, 103, 109);

            draw_text(renderer, 34 * sx, 512 * sy,
                      rate_text, 135, 117, 123);

            /* PRIMARY ACTION: REPORT */

            draw_rect(renderer, 16 * sx, 555 * sy,
                      388 * sx, 90 * sy,
                      RED_R, RED_G, RED_B);

            draw_rect(renderer, 16 * sx, 555 * sy,
                      7 * sx, 90 * sy,
                      190, 91, 116);

            draw_text(renderer, 38 * sx, 580 * sy,
                      "REPORT A PROBLEM",
                      255, 255, 255);

            draw_text(renderer, 38 * sx, 612 * sy,
                      "TELL US WHAT NEEDS ATTENTION",
                      245, 220, 228);

            /* SECONDARY ACTION: PROBLEM LIST */

            draw_rect(renderer, 16 * sx, 665 * sy,
                      388 * sx, 85 * sy,
                      255, 255, 255);

            draw_rect(renderer, 16 * sx, 665 * sy,
                      5 * sx, 85 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 35 * sx, 689 * sy,
                      "VIEW PROBLEM LIST",
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 35 * sx, 720 * sy,
                      "BROWSE CAMPUS REPORTS",
                      115, 103, 109);

            /* ADMIN ACCESS */

            draw_rect(renderer, 16 * sx, 765 * sy,
                      388 * sx, 38 * sy,
                      242, 232, 235);

            draw_text(renderer, 35 * sx, 780 * sy,
                      "OPEN ADMIN DASHBOARD",
                      RED_R, RED_G, RED_B);
        }

        /* REPORT SCREEN */

        else if (screen == SCREEN_REPORT) {

            /* PAGE BACKGROUND */

            draw_rect(renderer, 0, 0, output_w, output_h,
                      249, 246, 247);

            /* BURGUNDY HEADER */

            draw_rect(renderer, 0, 0, output_w, 150 * sy,
                      RED_R, RED_G, RED_B);

            draw_rect(renderer, 0, 0, 7 * sx, 150 * sy,
                      190, 91, 116);

            draw_text(renderer, 25 * sx, 55 * sy,
                      "< BACK", 255, 255, 255);

            draw_text(renderer, 25 * sx, 105 * sy,
                      "REPORT A PROBLEM", 255, 255, 255);

            /* FORM CARD */

            draw_rect(renderer, 16 * sx, 170 * sy,
                      388 * sx, 620 * sy,
                      255, 255, 255);

            draw_rect(renderer, 16 * sx, 170 * sy,
                      388 * sx, 5 * sy,
                      RED_R, RED_G, RED_B);

            if (keyboard_visible) {

                draw_done_button(renderer, sx, sy);

                draw_text(renderer, 32 * sx, 163 * sy,
                          "TELL US WHAT NEEDS ATTENTION",
                          125, 105, 112);

                draw_field(renderer, sx, sy,
                           180, 55, "PROBLEM TITLE",
                           title, active == FIELD_TITLE);

                draw_field(renderer, sx, sy,
                           275, 55, "CAMPUS LOCATION",
                           location, active == FIELD_LOCATION);

                draw_field(renderer, sx, sy,
                           375, 100, "DESCRIPTION",
                           description, active == FIELD_DESCRIPTION);

                draw_text(renderer, 25 * sx, 500 * sy,
                          "Finish typing, then tap DONE.",
                          120, 105, 110);
            }
            else {

                draw_text(renderer, 32 * sx, 190 * sy,
                          "TELL US WHAT NEEDS ATTENTION",
                          125, 105, 112);

                /* TITLE */

                draw_field(renderer, sx, sy,
                           250, 55, "PROBLEM TITLE",
                           title, active == FIELD_TITLE);

                /* LOCATION */

                draw_field(renderer, sx, sy,
                           350, 55, "CAMPUS LOCATION",
                           location, active == FIELD_LOCATION);

                /* DESCRIPTION */

                draw_field(renderer, sx, sy,
                           450, 110, "DESCRIPTION",
                           description, active == FIELD_DESCRIPTION);

                /* CATEGORY */

                draw_text(renderer, 25 * sx, 590 * sy, "CATEGORY",
                          100, 85, 93);

                draw_rect(renderer, 20 * sx, 620 * sy,
                          380 * sx, 55 * sy,
                          249, 245, 247);

                draw_rect(renderer, 20 * sx, 620 * sy,
                          5 * sx, 55 * sy,
                          RED_R, RED_G, RED_B);

                draw_text(renderer, 35 * sx, 642 * sy,
                          categories[category],
                          RED_R, RED_G, RED_B);

                /* SEVERITY */

                draw_text(renderer, 25 * sx, 678 * sy, "SEVERITY",
                          100, 85, 93);

                draw_rect(renderer, 20 * sx, 700 * sy,
                          380 * sx, 55 * sy,
                          249, 245, 247);

                draw_rect(renderer, 20 * sx, 700 * sy,
                          5 * sx, 55 * sy,
                          severity >= 2 ? 190 : 175,
                          severity >= 2 ? 35 : 125,
                          severity >= 2 ? 45 : 35);

                draw_text(renderer, 35 * sx, 722 * sy,
                          severities[severity],
                          severity >= 2 ? 190 : RED_R,
                          severity >= 2 ? 35 : RED_G,
                          severity >= 2 ? 45 : RED_B);

                /* VALIDATION MESSAGE */

                if (error_message[0] != '\0') {
                    draw_text(renderer, 25 * sx, 775 * sy,
                              error_message, 200, 35, 35);
                }

                /* SUBMIT BUTTON */

                draw_button(renderer, sx, sy, 790,
                            "SUBMIT REPORT");
            }
        }

        /* PROBLEM LIST SCREEN */

        else if (screen == SCREEN_INCIDENTS) {
            size_t visible_count =
                filtered_report_count(incident_filter, search_query);

            char summary[96];

            draw_rect(renderer, 0, 0, output_w, 155 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 24 * sx, 42 * sy,
                      "< BACK", 255, 255, 255);

            draw_text(renderer, 24 * sx, 88 * sy,
                      "PROBLEM LIST", 255, 255, 255);

            draw_text(renderer, 24 * sx, 122 * sy,
                      "FILTER CAMPUS REPORTS BY CATEGORY",
                      245, 220, 228);

            if (keyboard_visible && active == FIELD_SEARCH) {
                draw_done_button(renderer, sx, sy);
            }

            draw_filter_chip(renderer, sx, sy,
                             16, 170, 190, "ALL",
                             incident_filter == -1);

            draw_filter_chip(renderer, sx, sy,
                             211, 170, 193, "FACILITIES",
                             incident_filter == 0);

            draw_filter_chip(renderer, sx, sy,
                             16, 210, 190, "CLEANLINESS",
                             incident_filter == 1);

            draw_filter_chip(renderer, sx, sy,
                             211, 210, 193, "SAFETY",
                             incident_filter == 2);

            draw_filter_chip(renderer, sx, sy,
                             16, 250, 190, "INTERNET",
                             incident_filter == 3);

            draw_filter_chip(renderer, sx, sy,
                             211, 250, 193, "OTHER",
                             incident_filter == 4);

            draw_rect(renderer, 16 * sx, 294 * sy,
                      388 * sx, 42 * sy,
                      active == FIELD_SEARCH ? 255 : 248,
                      active == FIELD_SEARCH ? 245 : 243,
                      active == FIELD_SEARCH ? 247 : 245);

            draw_text(renderer, 30 * sx, 309 * sy,
                      search_query[0] ?
                      search_query : "SEARCH TITLE LOCATION DESCRIPTION",
                      search_query[0] ? 55 : 145,
                      search_query[0] ? 45 : 135,
                      search_query[0] ? 50 : 140);

            if (report_count == 0) {
                draw_rect(renderer, 18 * sx, 335 * sy,
                          384 * sx, 190 * sy, 248, 243, 245);

                draw_text(renderer, 38 * sx, 375 * sy,
                          "ALL QUIET FOR NOW", RED_R, RED_G, RED_B);

                draw_text(renderer, 38 * sx, 420 * sy,
                          "No reports have been submitted yet.",
                          75, 75, 75);

                draw_text(renderer, 38 * sx, 460 * sy,
                          "Help improve campus by reporting an issue.",
                          105, 95, 100);

                draw_button(renderer, sx, sy, 570, "REPORT A PROBLEM");
            }
            else {
                snprintf(summary, sizeof(summary),
                         "%u OF %u REPORT(S) - NEWEST FIRST",
                         (unsigned)visible_count,
                         (unsigned)report_count);

                draw_text(renderer, 22 * sx, 342 * sy,
                          summary, RED_R, RED_G, RED_B);

                if (visible_count == 0) {
                    draw_rect(renderer, 18 * sx, 380 * sy,
                              384 * sx, 150 * sy, 248, 243, 245);

                    draw_text(renderer, 38 * sx, 420 * sy,
                              "NO MATCHING REPORTS",
                              RED_R, RED_G, RED_B);

                    draw_text(renderer, 38 * sx, 465 * sy,
                              "Try another search or filter.",
                              75, 75, 75);
                }
                else {
                    for (size_t row = 0; row < visible_count; ++row) {
                        size_t index =
                            filtered_report_index(row,
                                                  incident_filter,
                                                  search_query);

                        float y = 365.0f +
                                  (float)row * 125.0f -
                                  incidents_scroll;

                        if (index == (size_t)-1 ||
                            y < 355.0f || y > 810.0f) {
                            continue;
                        }

                        char meta[128];
                        char detail[80];

                        Uint8 sev_r = RED_R;
                        Uint8 sev_g = RED_G;
                        Uint8 sev_b = RED_B;

                        if (reports[index].severity == 0) {
                            sev_r = 45;
                            sev_g = 135;
                            sev_b = 80;
                        }
                        else if (reports[index].severity == 1) {
                            sev_r = 175;
                            sev_g = 125;
                            sev_b = 35;
                        }
                        else if (reports[index].severity == 3) {
                            sev_r = 190;
                            sev_g = 35;
                            sev_b = 45;
                        }

                        /* RESTORE REPORT INFORMATION */

                        snprintf(meta, sizeof(meta), "%s  /  %s",
                                 (reports[index].category >= 0 &&
                                  reports[index].category < 5)
                                 ? categories[reports[index].category] : "Other",
                                 (reports[index].severity >= 0 &&
                                  reports[index].severity < 4)
                                 ? severities[reports[index].severity] : "Medium");

                        snprintf(detail, sizeof(detail),
                                 "%.24s  -  %.32s",
                                 reports[index].location,
                                 reports[index].description);
                        /* CLEAN REPORT CARD */

                        draw_rect(renderer, 18 * sx, y * sy,
                                  384 * sx, 108 * sy,
                                  255, 255, 255);

                        /* SEVERITY INDICATOR */

                        draw_rect(renderer, 18 * sx, y * sy,
                                  5 * sx, 108 * sy,
                                  sev_r, sev_g, sev_b);

                        /* REPORT TITLE */

                        draw_text(renderer, 34 * sx, (y + 15) * sy,
                                  reports[index].title,
                                  65, 30, 42);

                        /* CATEGORY AND SEVERITY */

                        draw_text(renderer, 34 * sx, (y + 44) * sy,
                                  meta, sev_r, sev_g, sev_b);

                        /* INFORMATION DIVIDER */

                        draw_rect(renderer, 34 * sx, (y + 70) * sy,
                                  350 * sx, 1.5f * sy,
                                  237, 229, 232);

                        /* LOCATION AND DESCRIPTION */

                        draw_text(renderer, 34 * sx, (y + 79) * sy,
                                  detail, 100, 90, 95);
                    }
                }
            }
        }

        /* FULL REPORT DETAILS SCREEN */

        else if (screen == SCREEN_DETAIL) {
            if (selected_report >= report_count) {
                screen = detail_from_admin ? SCREEN_ADMIN : SCREEN_INCIDENTS;
            }
            else {
                const ReportRecord *item = &reports[selected_report];

                char line[64];
                char confirmation_label[64];

                draw_rect(renderer, 0, 0, output_w, 165 * sy,
                          RED_R, RED_G, RED_B);

                draw_text(renderer, 24 * sx, 48 * sy,
                          "< BACK", 255, 255, 255);

                draw_text(renderer, 24 * sx, 100 * sy,
                          "REPORT DETAILS", 255, 255, 255);

                /* REPORT DETAILS CARD */

                draw_rect(renderer, 18 * sx, 195 * sy,
                          384 * sx, 590 * sy,
                          255, 255, 255);

                draw_rect(renderer, 18 * sx, 195 * sy,
                          384 * sx, 5 * sy,
                          RED_R, RED_G, RED_B);

                /* PROBLEM TITLE */

                draw_text(renderer, 34 * sx, 225 * sy,
                          "PROBLEM TITLE", 135, 112, 119);

                draw_text(renderer, 34 * sx, 260 * sy,
                          item->title, RED_R, RED_G, RED_B);

                draw_rect(renderer, 34 * sx, 294 * sy,
                          350 * sx, 1.5f * sy,
                          237, 229, 232);

                /* CATEGORY PANEL */

                draw_rect(renderer, 30 * sx, 310 * sy,
                          170 * sx, 86 * sy,
                          249, 245, 247);

                draw_text(renderer, 44 * sx, 322 * sy,
                          "CATEGORY", 135, 112, 119);

                draw_text(renderer, 44 * sx, 357 * sy,
                          (item->category >= 0 && item->category < 5)
                          ? categories[item->category] : "Other",
                          65, 45, 50);

                /* SEVERITY PANEL */

                draw_rect(renderer, 211 * sx, 310 * sy,
                          173 * sx, 86 * sy,
                          249, 245, 247);

                draw_text(renderer, 225 * sx, 322 * sy,
                          "SEVERITY", 135, 112, 119);

                draw_text(renderer, 225 * sx, 357 * sy,
                          (item->severity >= 0 && item->severity < 4)
                          ? severities[item->severity] : "Medium",
                          (item->severity >= 2) ? 190 : RED_R,
                          (item->severity >= 2) ? 35 : RED_G,
                          (item->severity >= 2) ? 45 : RED_B);

                /* CAMPUS LOCATION */

                draw_text(renderer, 34 * sx, 420 * sy,
                          "CAMPUS LOCATION", 135, 112, 119);

                draw_text(renderer, 34 * sx, 455 * sy,
                          item->location, 65, 45, 50);

                draw_rect(renderer, 34 * sx, 490 * sy,
                          350 * sx, 1.5f * sy,
                          237, 229, 232);

                /* DESCRIPTION */

                draw_text(renderer, 34 * sx, 520 * sy,
                          "DESCRIPTION", 135, 112, 119);

                for (int i = 0; i < 5; ++i) {
                    size_t offset = (size_t)i * 38U;

                    if (offset >= strlen(item->description)) break;

                    snprintf(line, sizeof(line), "%.*s", 38,
                             item->description + offset);

                    draw_text(renderer, 34 * sx,
                              (555.0f + (float)i * 32.0f) * sy,
                              line, 65, 45, 50);
                }

                /* STATUS SECTION */

                draw_rect(renderer, 30 * sx, 695 * sy,
                          354 * sx, 1.5f * sy,
                          237, 229, 232);

                draw_text(renderer, 34 * sx, 710 * sy,
                          "REPORT STATUS", 135, 112, 119);

                draw_rect(renderer, 30 * sx, 735 * sy,
                          170 * sx, 38 * sy,
                          item->status == 2 ? 235 : 249,
                          item->status == 2 ? 246 : 245,
                          item->status == 2 ? 239 : 247);

                draw_text(renderer, 42 * sx, 744 * sy,
                          report_status_name(item->status),
                          item->status == 2 ? 35 : RED_R,
                          item->status == 2 ? 125 : RED_G,
                          item->status == 2 ? 75 : RED_B);

                /* UPDATE BUTTON - ORIGINAL POSITION */

                draw_rect(renderer, 220 * sx, 720 * sy,
                          165 * sx, 48 * sy,
                          RED_R, RED_G, RED_B);

                draw_text(renderer, 260 * sx, 740 * sy,
                          "UPDATE", 255, 255, 255);

                /* CONFIRMATION BUTTON - ORIGINAL POSITION */

                snprintf(confirmation_label,
                         sizeof(confirmation_label),
                         "SAME ISSUE: %d  + CONFIRM",
                         item->confirmations);

                draw_rect(renderer, 24 * sx, 775 * sy,
                          372 * sx, 32 * sy,
                          RED_R, RED_G, RED_B);

                draw_text(renderer, 45 * sx, 787 * sy,
                          confirmation_label,
                          255, 255, 255);
            }
        }

        /* CONFIRMATION SCREEN */

        else if (screen == SCREEN_CONFIRMATION) {
            draw_rect(renderer, 0, 0, output_w, 225 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 24 * sx, 55 * sy,
                      "PULSEMAP", 255, 255, 255);

            draw_text(renderer, 24 * sx, 112 * sy,
                      "REPORT RECEIVED", 255, 255, 255);

            draw_rect(renderer, 20 * sx, 275 * sy,
                      380 * sx, 150 * sy,
                      248, 243, 245);

            draw_text(renderer, 40 * sx, 315 * sy,
                      "THANK YOU FOR SPEAKING UP",
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 40 * sx, 360 * sy,
                      "Your report is saved on this device.",
                      65, 65, 65);

            draw_button(renderer, sx, sy,
                        470, "RETURN TO DASHBOARD");

            draw_button(renderer, sx, sy,
                        570, "VIEW PROBLEM LIST");
        }

        /* ADMIN DASHBOARD SCREEN */

        else if (screen == SCREEN_ADMIN) {
            char total[32];
            char submitted[32];
            char reviewing[32];
            char resolved[32];
            char score[32];

            size_t visible_count =
                report_count < 4 ? report_count : 4;

            snprintf(total, sizeof(total), "%u",
                     (unsigned)report_count);

            snprintf(submitted, sizeof(submitted), "%u",
                     (unsigned)submitted_report_count());

            snprintf(reviewing, sizeof(reviewing), "%u",
                     (unsigned)under_review_report_count());

            snprintf(resolved, sizeof(resolved), "%u",
                     (unsigned)resolved_report_count());

            snprintf(score, sizeof(score), "%d%%",
                     accountability_index());

            draw_rect(renderer, 0, 0, output_w, 155 * sy,
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 24 * sx, 42 * sy,
                      "< BACK", 255, 255, 255);

            draw_text(renderer, 24 * sx, 88 * sy,
                      "ADMIN DASHBOARD", 255, 255, 255);

            draw_text(renderer, 24 * sx, 122 * sy,
                      "LOCAL REPORT MANAGEMENT",
                      245, 220, 228);

            /* OVERVIEW CARD */

            draw_rect(renderer, 16 * sx, 175 * sy,
                      388 * sx, 150 * sy, 248, 243, 245);

            draw_text(renderer, 32 * sx, 195 * sy,
                      "CAMPUS OVERVIEW", RED_R, RED_G, RED_B);

            draw_text(renderer, 40 * sx, 240 * sy,
                      total, RED_R, RED_G, RED_B);

            draw_text(renderer, 40 * sx, 275 * sy,
                      "TOTAL", 90, 75, 80);

            draw_text(renderer, 145 * sx, 240 * sy,
                      submitted, RED_R, RED_G, RED_B);

            draw_text(renderer, 145 * sx, 275 * sy,
                      "NEW", 90, 75, 80);

            draw_text(renderer, 245 * sx, 240 * sy,
                      reviewing, 175, 125, 35);

            draw_text(renderer, 245 * sx, 275 * sy,
                      "REVIEW", 90, 75, 80);

            draw_text(renderer, 335 * sx, 240 * sy,
                      resolved, 35, 125, 75);

            draw_text(renderer, 335 * sx, 275 * sy,
                      "DONE", 90, 75, 80);

            /* ACCOUNTABILITY CARD */

            draw_rect(renderer, 16 * sx, 340 * sy,
                      388 * sx, 75 * sy, 255, 255, 255);

            draw_text(renderer, 32 * sx, 357 * sy,
                      "ACCOUNTABILITY INDEX",
                      RED_R, RED_G, RED_B);

            draw_text(renderer, 32 * sx, 385 * sy,
                      score, RED_R, RED_G, RED_B);

            draw_text(renderer, 105 * sx, 385 * sy,
                      "RESOLUTION RATE",
                      100, 90, 95);

            /* RECENT REPORTS */

            draw_text(renderer, 22 * sx, 435 * sy,
                      "RECENT REPORTS - TAP TO MANAGE",
                      RED_R, RED_G, RED_B);

            if (report_count == 0) {
                draw_rect(renderer, 18 * sx, 475 * sy,
                          384 * sx, 110 * sy, 248, 243, 245);

                draw_text(renderer, 38 * sx, 510 * sy,
                          "NO REPORTS YET",
                          RED_R, RED_G, RED_B);

                draw_text(renderer, 38 * sx, 550 * sy,
                          "New reports will appear here.",
                          90, 80, 85);
            }
            else {
                for (size_t row = 0; row < visible_count; ++row) {
                    size_t index = report_count - 1 - row;
                    float y = 465.0f + (float)row * 85.0f;

                    char status_line[96];

                    draw_rect(renderer, 18 * sx, y * sy,
                              384 * sx, 75 * sy, 248, 243, 245);

                    draw_rect(renderer, 18 * sx, y * sy,
                              4 * sx, 75 * sy, RED_R, RED_G, RED_B);

                    draw_text(renderer, 32 * sx, (y + 12) * sy,
                              reports[index].title,
                              65, 30, 42);

                    snprintf(status_line, sizeof(status_line),
                             "%s / %.30s",
                             report_status_name(reports[index].status),
                             reports[index].location);

                    draw_text(renderer, 32 * sx, (y + 45) * sy,
                              status_line, 100, 85, 90);
                }
            }

            draw_text(renderer, 24 * sx, 805 * sy,
                      "LOCAL ADMIN PROTOTYPE",
                      130, 110, 115);
        }

        if (screen == SCREEN_DASHBOARD ||
            screen == SCREEN_INCIDENTS ||
            screen == SCREEN_DETAIL) {

            draw_bottom_nav(renderer, sx, sy, screen);
        }

        SDL_RenderPresent(renderer);
    }

    SDL_StopTextInput(window);

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);

    SDL_Quit();

    return 0;
}

