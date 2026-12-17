#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

#include "standalone_page.h"
#include "pm3_cmd.h"
#include "proxmark5_frame.h"

#define STANDALONE_VIEW_ROWS       4
#define STANDALONE_VIEW_TIMEOUT_MS 5000
// A started mode runs on the PM5 until it exits, so it gets its own timeout.
#define STANDALONE_RUN_TIMEOUT_MS  60000
// How long a transient "Saved"/"Failed" line stays on screen.
#define STANDALONE_NOTICE_MS       1200

typedef enum {
    StandaloneLoading,
    StandaloneReady,
    StandaloneError,
    StandalonePicking,
    StandaloneLayout,
    StandaloneConfirmClear,
    StandaloneSaving,
    StandaloneRunning,
    StandaloneStopping,
    StandaloneStopResult,
} StandaloneStage;

typedef enum {
    StandaloneJobNone,
    StandaloneJobRefresh,
    StandaloneJobAssign,
    StandaloneJobLayout,
    StandaloneJobRun,
    StandaloneJobStop,
} StandaloneJob;

typedef struct {
    StandaloneStage stage;
    bool showing_modes;
    bool setup_selected;
    uint8_t layout_cursor;
    uint8_t mode_cursor;
    uint8_t mode_count;
    uint8_t slot_cursor;
    uint8_t pick_cursor;
    int error;
    bool favorites_error;
    bool check_build;
    bool accept_result; // Ignore the previous worker during a quick reopen.
    uint32_t notice_until;
    char notice[16];
    char ids[STANDALONE_MODES_MAX][STANDALONE_MODE_ID_MAX];
    pm5_favorites_t settings;
    char running[STANDALONE_MODE_ID_MAX];
} StandaloneModel;

struct StandalonePage {
    View* view;
    FuriThread* worker;
    volatile bool cancel;
    StandaloneJob pending;
    bool notice_pending;
    bool ok_down;
};

static uint8_t standalone_pages(uint8_t count) {
    return count ? (count + STANDALONE_VIEW_ROWS - 1) / STANDALONE_VIEW_ROWS : 1;
}

// Wraps within count; count 0 stays at 0.
static uint8_t standalone_move(uint8_t index, uint8_t count, bool up) {
    if(!count) return 0;
    return (index + (up ? count - 1 : 1)) % count;
}

// Pages by a whole row, keeping the row offset so the cursor stays put.
static uint8_t standalone_page_step(uint8_t index, uint8_t count, bool left) {
    if(!count) return 0;
    uint8_t pages = standalone_pages(count);
    uint8_t page = index / STANDALONE_VIEW_ROWS;
    uint8_t row = index % STANDALONE_VIEW_ROWS;
    page = standalone_move(page, pages, left);
    uint8_t next = page * STANDALONE_VIEW_ROWS + row;
    return next < count ? next : count - 1;
}

static void standalone_draw_row(Canvas* canvas, uint8_t row, const char* label, bool selected) {
    uint8_t top = 14 + row * 9;
    if(selected) {
        elements_slightly_rounded_box(canvas, 1, top, 123, 9);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, 5, top + 7, label);
    if(selected) canvas_set_color(canvas, ColorBlack);
}

static const struct {
    uint8_t count;
    const char* label;
} layouts[] = {
    {1, "1   Run slot 1 directly"},
    {STANDALONE_FAV_SLOTS, "4   One LED per slot"},
    {PM5_FAV_MAX, "15  Binary LEDs"},
};

static void standalone_draw_layout(Canvas* canvas, const StandaloneModel* model) {
    canvas_draw_str(canvas, 4, 10, "Button slots");
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < COUNT_OF(layouts); i++) {
        standalone_draw_row(canvas, i, layouts[i].label, i == model->layout_cursor);
    }
    canvas_draw_str(canvas, 4, 48, "Hidden slots stay saved");
    elements_button_center(canvas, "Apply");
}

static bool standalone_can_stop(const StandaloneModel* model) {
    return !model->check_build && (model->error == PM3_ETIMEOUT || model->error == PM3_EIO);
}

static void standalone_draw(Canvas* canvas, void* context) {
    const StandaloneModel* model = context;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);

    if(model->stage == StandaloneLoading || model->stage == StandaloneSaving) {
        canvas_draw_str(canvas, 4, 10, "Standalone");
        canvas_set_font(canvas, FontSecondary);
        bool saving = model->stage == StandaloneSaving;
        canvas_draw_str(canvas, 4, 28, saving ? "Saving..." : "Reading PM5 modes...");
        if(!saving) elements_button_center(canvas, "Cancel");
        return;
    }
    if(model->stage == StandaloneStopping || model->stage == StandaloneStopResult) {
        canvas_draw_str(canvas, 4, 10, "Stop mode");
        canvas_set_font(canvas, FontSecondary);
        if(model->stage == StandaloneStopping) {
            canvas_draw_str(canvas, 4, 28, "Waiting for PM5...");
        } else if(model->error == PM3_SUCCESS) {
            canvas_draw_str(canvas, 4, 28, "PM5 responding");
            elements_button_center(canvas, "Reload");
        } else {
            canvas_draw_str(canvas, 4, 24, "Stop unconfirmed");
            canvas_draw_str(canvas, 4, 37, "Try the PM5 button");
            elements_button_left(canvas, "Stop");
            elements_button_center(canvas, "Retry");
        }
        return;
    }
    if(model->stage == StandaloneError) {
        if(model->check_build || model->error == PM3_ENOTIMPL || model->error == PM3_EDEVNOTSUPP) {
            canvas_draw_str(canvas, 4, 10, model->check_build ? "Check PM5 build" : "No PM5MULTI");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(
                canvas,
                4,
                23,
                model->check_build ? "PM5 replies to ping" : "Launcher not compiled");
            canvas_draw_str(canvas, 4, 34, "Build firmware with");
            canvas_draw_str(canvas, 4, 45, "STANDALONE=PM5MULTI");
            elements_button_center(canvas, "Retry");
            return;
        }
        canvas_draw_str(canvas, 4, 10, "Standalone");
        canvas_set_font(canvas, FontSecondary);
        if(model->error == PM3_EOPABORTED) {
            canvas_draw_str(
                canvas, 4, 28, model->favorites_error ? "Changed on PM5" : "Cancelled");
            elements_button_center(canvas, "Retry");
            return;
        }
        const char* detail = model->favorites_error ? "Favourites unavailable" :
                                                      "Modes unavailable";
        if(standalone_can_stop(model)) detail = "Mode may be running";
        canvas_draw_str(canvas, 4, 25, detail);
        const char* reason = "PM5 error";
        switch(model->error) {
        case PM3_ETIMEOUT:
            reason = "No reply from PM5";
            break;
        case PM3_EIO:
            reason = "PM5 link unavailable";
            break;
        case PM3_EFLASH:
            reason = "PM5 flash error";
            break;
        case PM3_EMALLOC:
            reason = "Low memory";
            break;
        case PM3_ESOFT:
            reason = "Invalid reply";
            break;
        }
        char message[32];
        snprintf(message, sizeof(message), "%s (%d)", reason, model->error);
        canvas_draw_str(canvas, 4, 37, message);
        if(standalone_can_stop(model)) elements_button_left(canvas, "Stop");
        elements_button_center(canvas, "Retry");
        return;
    }
    if(model->stage == StandaloneLayout) {
        standalone_draw_layout(canvas, model);
        return;
    }
    if(model->stage == StandaloneConfirmClear) {
        char heading[24];
        snprintf(heading, sizeof(heading), "Clear slot %u?", model->slot_cursor + 1U);
        canvas_draw_str(canvas, 4, 10, heading);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 26, model->settings.favs[model->slot_cursor]);
        canvas_draw_str(canvas, 4, 41, "Back to cancel");
        elements_button_center(canvas, "Clear");
        return;
    }
    if(model->stage == StandaloneRunning) {
        canvas_draw_str(canvas, 4, 10, "Running");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 25, model->running);
        canvas_draw_str(canvas, 4, 37, "Back only ends wait");
        elements_button_center(canvas, "Stop mode");
        return;
    }

    bool picking = model->stage == StandalonePicking;
    bool slots = !picking && !model->showing_modes;
    uint8_t cursor = picking ? model->pick_cursor :
                     slots   ? model->slot_cursor :
                               model->mode_cursor;
    bool setup = slots && model->setup_selected;
    uint8_t count = slots ? model->settings.active : model->mode_count + picking;
    uint8_t page = cursor / STANDALONE_VIEW_ROWS;
    char line[32];
    if(picking) {
        snprintf(line, sizeof(line), "Assign slot %u", model->slot_cursor + 1U);
    } else if(slots && model->settings.version) {
        snprintf(line, sizeof(line), "%sSlots: %u", setup ? "> " : "", count);
    } else {
        snprintf(line, sizeof(line), "%s", slots ? "Button Slots" : "Modes");
    }
    canvas_draw_str(canvas, 4, 10, line);
    canvas_set_font(canvas, FontSecondary);
    if(slots && model->settings.version) {
        canvas_draw_str_aligned(
            canvas, 124, 10, AlignRight, AlignBottom, setup ? "1 / 4 / 15" : "Hold Left: Setup");
    } else if(!slots || count > STANDALONE_VIEW_ROWS) {
        snprintf(line, sizeof(line), "%u/%u", page + 1U, (unsigned)standalone_pages(count));
        canvas_draw_str_aligned(canvas, 124, 10, AlignRight, AlignBottom, line);
    }

    for(uint8_t row = 0; row < STANDALONE_VIEW_ROWS; row++) {
        uint8_t index = page * STANDALONE_VIEW_ROWS + row;
        if(index >= count) break;
        if(picking) {
            snprintf(line, sizeof(line), "%s", index ? model->ids[index - 1] : "(empty)");
        } else {
            const char* id = slots ? model->settings.favs[index] : model->ids[index];
            snprintf(line, sizeof(line), "%u: %s", index + 1U, id[0] ? id : "(empty)");
        }
        standalone_draw_row(canvas, row, line, !setup && index == cursor);
    }
    if(count > STANDALONE_VIEW_ROWS) {
        elements_scrollbar_pos(canvas, 128, 14, 36, page, standalone_pages(count));
    }
    if(setup) {
        elements_button_center(canvas, "Change");
    } else if(model->notice[0]) {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, model->notice);
    } else {
        bool first = !picking && page == 0;
        bool last = !picking && page + 1 == standalone_pages(count);
        elements_button_left(canvas, slots ? "Assign" : first ? "Slots" : "Prev");
        elements_button_right(canvas, slots ? "Modes" : last ? "Slots" : "Next");
        const char* action = "Run";
        if(picking)
            action = cursor ? "Set" : model->settings.favs[model->slot_cursor][0] ? "Clear" : "OK";
        else if(slots && !model->settings.favs[cursor][0])
            action = "Edit";
        elements_button_center(canvas, action);
    }
}

static int standalone_read_modes(standalone_modes_t* modes) {
    int result = proxmark5_frame_request_fixed(
        CMD_STANDALONE_MODES, modes, sizeof(*modes), STANDALONE_VIEW_TIMEOUT_MS);
    if(result != PM3_SUCCESS) return result;
    if(!modes->count || modes->count > STANDALONE_MODES_MAX) return PM3_ESOFT;
    for(uint8_t i = 0; i < modes->count; i++) {
        if(!modes->ids[i][0] || !memchr(modes->ids[i], 0, STANDALONE_MODE_ID_MAX))
            return PM3_ESOFT;
    }
    return PM3_SUCCESS;
}

static int standalone_decode_favs(pm5_favorites_t* settings, const PacketResponseNG* packet) {
    if(packet->length == sizeof(standalone_favs_t)) {
        memset(settings, 0, sizeof(*settings));
        settings->active = STANDALONE_FAV_SLOTS;
        memcpy(settings->favs, packet->data.asBytes, packet->length);
    } else if(packet->length == sizeof(*settings)) {
        memcpy(settings, packet->data.asBytes, sizeof(*settings));
        if(settings->version != PM5_FAV_VERSION || !pm5_valid_slot_count(settings->active))
            return PM3_ESOFT;
    } else {
        return PM3_ESOFT;
    }
    for(uint8_t i = 0; i < PM5_FAV_MAX; i++) {
        if(!memchr(settings->favs[i], 0, STANDALONE_MODE_ID_MAX)) return PM3_ESOFT;
    }
    return PM3_SUCCESS;
}

static int standalone_request(
    uint16_t command,
    void* request,
    size_t length,
    void* reply,
    const volatile bool* cancel) {
    // Synchronizing the link inside SendCommandNG counts towards the timeout.
    uint32_t timeout = command == CMD_PM5_STANDALONE_START ? STANDALONE_RUN_TIMEOUT_MS :
                                                             STANDALONE_VIEW_TIMEOUT_MS;
    clearCommandBuffer();
    const uint32_t start = furi_get_tick();
    bool sent = SendCommandNG(command, request, length);
    const uint32_t elapsed = furi_get_tick() - start;
    int result;
    if(*cancel || elapsed >= timeout) {
        if(sent) proxmark5_frame_require_sync();
        result = *cancel ? PM3_EOPABORTED : PM3_ETIMEOUT;
    } else if(!sent) {
        result = PM3_EIO;
    } else {
        PacketResponseNG packet;
        result = proxmark5_frame_wait(command, &packet, timeout - elapsed, cancel);
        if(result == PM3_SUCCESS) result = packet.status;
        if(result == PM3_SUCCESS && command == CMD_STANDALONE_FAVS)
            result = standalone_decode_favs(reply, &packet);
    }
    return result;
}

typedef struct {
    StandalonePage* page;
    StandaloneJob job;
    union {
        pm5_fav_update_t update;
        pm5_button_slots_t layout;
        pm5_standalone_start_t run;
    };
} StandaloneJobArgs;

static int standalone_execute(
    StandaloneJobArgs* args,
    standalone_modes_t* modes,
    pm5_favorites_t* favorites,
    bool* favorites_error) {
    const volatile bool* cancel = &args->page->cancel;
    if(args->job == StandaloneJobStop) {
        return proxmark5_frame_break_loop() ? PM3_SUCCESS : PM3_ETIMEOUT;
    }
    if(args->job == StandaloneJobRun) {
        return standalone_request(
            CMD_PM5_STANDALONE_START, &args->run, sizeof(args->run), NULL, cancel);
    }

    int result;
    if(args->job == StandaloneJobAssign) {
        size_t length = args->update.active ? sizeof(args->update) : sizeof(args->update.change);
        result = standalone_request(CMD_STANDALONE_FAV_SET, &args->update, length, NULL, cancel);
    } else if(args->job == StandaloneJobLayout) {
        result = standalone_request(
            CMD_PM5_BUTTON_SLOTS, &args->layout, sizeof(args->layout), NULL, cancel);
    } else {
        result = standalone_read_modes(modes);
    }
    if(result != PM3_SUCCESS || *cancel) return result;

    uint8_t version = PM5_FAV_VERSION;
    result = standalone_request(CMD_STANDALONE_FAVS, &version, sizeof(version), favorites, cancel);
    *favorites_error = result != PM3_SUCCESS;
    return result;
}

static int32_t standalone_worker(void* context) {
    StandaloneJobArgs* args = context;
    StandalonePage* page = args->page;
    int result = PM3_EOPABORTED;
    bool favorites_error = false;
    bool check_build = false;
    standalone_modes_t modes = {0};
    pm5_favorites_t favorites = {0};
    if(proxmark5_frame_begin_operation(&page->cancel)) {
        result = standalone_execute(args, &modes, &favorites, &favorites_error);
        // Older single-mode firmware logs unknown commands without replying.
        if(args->job == StandaloneJobRefresh && result == PM3_ETIMEOUT && !favorites_error &&
           !page->cancel) {
            check_build = proxmark5_frame_echo(NULL);
        }
        proxmark5_frame_end_operation();
    }

    StandaloneModel* model = view_get_model(page->view);
    if(!model->accept_result) {
        view_commit_model(page->view, false);
        free(args);
        return 0;
    }
    if(page->cancel) result = PM3_EOPABORTED;
    model->error = result;
    model->check_build = check_build && !page->cancel;
    model->favorites_error = favorites_error && result != PM3_EOPABORTED;
    model->stage = StandaloneReady;
    const char* notice = NULL;
    if(args->job == StandaloneJobStop) {
        model->stage = StandaloneStopResult;
    } else if(args->job == StandaloneJobRun) {
        if(standalone_can_stop(model)) {
            model->stage = StandaloneError;
        } else {
            notice = result == PM3_SUCCESS    ? "Done" :
                     result == PM3_EOPABORTED ? "Wait cancelled" :
                                                "Run failed";
        }
    } else if(result == PM3_SUCCESS) {
        model->settings = favorites;
        model->setup_selected = false;
        if(model->slot_cursor >= favorites.active) model->slot_cursor = 0;
        if(args->job == StandaloneJobRefresh) {
            model->mode_count = modes.count;
            memcpy(model->ids, modes.ids, sizeof(model->ids));
            model->showing_modes = false;
            model->mode_cursor = 0;
        } else if(args->job == StandaloneJobLayout) {
            bool saved = favorites.version && favorites.active == args->layout.active;
            notice = saved ? "Saved" : "Not saved";
        } else {
            if(strcmp(favorites.favs[args->update.change.slot], args->update.change.id) != 0)
                notice = "Not saved";
            else
                notice = args->update.change.id[0] ? "Saved" : "Slot cleared";
        }
    } else if(args->job != StandaloneJobRefresh && result == PM3_EOPABORTED && !page->cancel) {
        model->stage = StandaloneError;
        model->favorites_error = true;
    } else if(args->job != StandaloneJobRefresh && !favorites_error) {
        notice = "Save failed";
    } else {
        model->stage = StandaloneError;
    }
    snprintf(model->notice, sizeof(model->notice), "%s", notice ? notice : "");
    model->notice_until = furi_get_tick() + STANDALONE_NOTICE_MS;
    view_commit_model(page->view, true);
    free(args);
    return 0;
}

static void standalone_spawn(StandalonePage* page, const StandaloneJobArgs* job) {
    StandaloneJobArgs* args = malloc(sizeof(*args));
    *args = *job;
    args->page = page;
    page->cancel = false;
    page->pending = StandaloneJobNone;
    page->notice_pending = args->job != StandaloneJobRefresh;
    // Leave room for the mode list, packet and SPI transmit buffer.
    page->worker = furi_thread_alloc_ex("PM5Modes", 6144, standalone_worker, args);
    furi_thread_start(page->worker);
}

static bool standalone_reap(StandalonePage* page) {
    if(!page->worker) return true;
    if(furi_thread_get_state(page->worker) != FuriThreadStateStopped) return false;
    furi_thread_free(page->worker);
    page->worker = NULL;
    return true;
}

void standalone_page_tick(StandalonePage* page) {
    if(!standalone_reap(page)) return;
    if(page->pending != StandaloneJobNone) {
        StandaloneModel* model = view_get_model(page->view);
        model->accept_result = true;
        view_commit_model(page->view, false);
        standalone_spawn(page, &(StandaloneJobArgs){.job = page->pending});
        return;
    }
    // The short OK event arrives on release, possibly after the notice expires.
    if(!page->notice_pending || page->ok_down) return;
    StandaloneModel* model = view_get_model(page->view);
    bool expired = !model->notice[0] || (int32_t)(furi_get_tick() - model->notice_until) >= 0;
    if(expired) {
        model->notice[0] = 0;
        page->notice_pending = false;
    }
    view_commit_model(page->view, expired);
}

static void standalone_begin_pick(StandaloneModel* model) {
    const char* current = model->settings.favs[model->slot_cursor];
    model->pick_cursor = 0;
    for(uint8_t i = 0; i < model->mode_count; i++) {
        if(strcmp(current, model->ids[i]) == 0) {
            model->pick_cursor = i + 1; // Row 0 is (empty).
            break;
        }
    }
    model->stage = StandalonePicking;
}

static void standalone_browse(StandaloneModel* model, bool left) {
    if(!model->showing_modes) {
        if(left) {
            standalone_begin_pick(model);
        } else {
            model->showing_modes = true;
            model->mode_cursor = 0;
        }
        return;
    }

    // The button slots sit between the first and last mode pages.
    uint8_t page = model->mode_cursor / STANDALONE_VIEW_ROWS;
    if(left ? page == 0 : page + 1 == standalone_pages(model->mode_count)) {
        model->showing_modes = false;
    } else {
        model->mode_cursor = standalone_page_step(model->mode_cursor, model->mode_count, left);
    }
}

static bool standalone_input(InputEvent* event, void* context) {
    StandalonePage* page = context;
    InputKey key = event->key;
    if(key == InputKeyOk && (event->type == InputTypePress || event->type == InputTypeRelease)) {
        page->ok_down = event->type == InputTypePress;
        return false;
    }
    bool scroll = event->type == InputTypeRepeat && (key == InputKeyUp || key == InputKeyDown);
    bool setup = event->type == InputTypeLong && key == InputKeyLeft;
    bool long_back = event->type == InputTypeLong && key == InputKeyBack;
    if(event->type != InputTypeShort && !scroll && !setup && !long_back) return false;

    bool idle = standalone_reap(page);
    bool handled = true;
    bool redraw = false;
    StandaloneJobArgs args = {0};
    StandaloneModel* model = view_get_model(page->view);
    uint8_t slot = model->slot_cursor;

    // Leaving the view cancels the worker and discards any queued Stop.
    if(model->stage == StandaloneSaving || model->stage == StandaloneStopping) {
        view_commit_model(page->view, false);
        return true;
    }
    if(setup &&
       (model->stage != StandaloneReady || model->showing_modes || !model->settings.version)) {
        view_commit_model(page->view, false);
        return false;
    }

    bool retry = model->stage == StandaloneError || model->stage == StandaloneStopResult;
    if(model->stage == StandaloneRunning && key == InputKeyOk) {
        // Cancel only the wait. Let the worker release the link before sending Stop.
        model->accept_result = false;
        model->stage = StandaloneStopping;
        page->cancel = true;
        page->pending = StandaloneJobStop;
        redraw = true;
    } else if(retry && idle && key == InputKeyLeft && standalone_can_stop(model)) {
        model->accept_result = true;
        model->stage = StandaloneStopping;
        args.job = StandaloneJobStop;
        redraw = true;
    } else if(retry && key == InputKeyOk && idle) {
        model->accept_result = true;
        model->stage = StandaloneLoading;
        args.job = StandaloneJobRefresh;
        redraw = true;
    } else if(model->stage == StandaloneLoading || model->stage == StandaloneRunning) {
        if(key == InputKeyOk || key == InputKeyBack) {
            page->cancel = true;
            if(page->pending) {
                page->pending = StandaloneJobNone;
                model->stage = StandaloneError;
                model->favorites_error = false;
                model->check_build = false;
                model->error = PM3_EOPABORTED;
                redraw = true;
            }
            handled = key == InputKeyOk;
        } else {
            handled = false;
        }
    } else if(model->stage == StandaloneLayout) {
        if(key == InputKeyUp || key == InputKeyDown) {
            model->layout_cursor =
                standalone_move(model->layout_cursor, COUNT_OF(layouts), key == InputKeyUp);
        } else if(key == InputKeyBack) {
            model->stage = StandaloneReady;
        } else if(key == InputKeyOk && idle) {
            args.layout.previous = model->settings.active;
            args.layout.active = layouts[model->layout_cursor].count;
            if(args.layout.active == args.layout.previous) {
                model->stage = StandaloneReady;
            } else {
                model->stage = StandaloneSaving;
                args.job = StandaloneJobLayout;
            }
        } else {
            handled = false;
        }
        redraw = handled;
    } else if(model->stage == StandaloneConfirmClear) {
        if(key == InputKeyBack) {
            model->stage = StandalonePicking;
        } else if(key == InputKeyOk && idle) {
            model->stage = StandaloneSaving;
            args.job = StandaloneJobAssign;
        } else {
            handled = false;
        }
        redraw = handled;
    } else if(model->stage == StandalonePicking) {
        uint8_t count = model->mode_count + 1; // Entry 0 clears the slot.
        if(key == InputKeyUp || key == InputKeyDown) {
            model->pick_cursor = standalone_move(model->pick_cursor, count, key == InputKeyUp);
        } else if(key == InputKeyLeft || key == InputKeyRight) {
            model->pick_cursor =
                standalone_page_step(model->pick_cursor, count, key == InputKeyLeft);
        } else if(key == InputKeyBack) {
            model->stage = StandaloneReady;
        } else if(key == InputKeyOk && idle) {
            const char* selected = model->pick_cursor ? model->ids[model->pick_cursor - 1] : "";
            if(strcmp(model->settings.favs[slot], selected) == 0) {
                model->stage = StandaloneReady;
            } else if(!model->pick_cursor) {
                model->stage = StandaloneConfirmClear;
            } else {
                memcpy(args.update.change.id, selected, sizeof(args.update.change.id));
                model->stage = StandaloneSaving;
                args.job = StandaloneJobAssign;
            }
        } else {
            handled = false;
        }
        redraw = handled;
    } else if(model->stage == StandaloneReady) {
        bool dismiss = model->notice[0] && key == InputKeyOk;
        model->notice[0] = 0;
        if(dismiss) {
            view_commit_model(page->view, true);
            return true;
        }
        if(setup || (model->setup_selected && key == InputKeyOk)) {
            for(uint8_t i = 0; i < COUNT_OF(layouts); i++) {
                if(layouts[i].count == model->settings.active) model->layout_cursor = i;
            }
            model->setup_selected = false;
            model->stage = StandaloneLayout;
        } else if(model->setup_selected && key == InputKeyBack) {
            model->setup_selected = false;
        } else if(key == InputKeyUp || key == InputKeyDown) {
            bool up = key == InputKeyUp;
            uint8_t count = model->settings.active;
            if(model->showing_modes) {
                model->mode_cursor = standalone_move(model->mode_cursor, model->mode_count, up);
            } else if(model->setup_selected) {
                model->setup_selected = false;
                model->slot_cursor = up ? count - 1 : 0;
            } else if(model->settings.version && (up ? slot == 0 : slot + 1 == count)) {
                model->setup_selected = true;
            } else {
                model->slot_cursor = standalone_move(slot, count, up);
            }
        } else if(model->setup_selected) {
            handled = false;
        } else if(model->showing_modes && key == InputKeyBack) {
            model->showing_modes = false;
        } else if(key == InputKeyLeft || key == InputKeyRight) {
            standalone_browse(model, key == InputKeyLeft);
        } else if(key == InputKeyOk && idle) {
            const char* selected = model->showing_modes ? model->ids[model->mode_cursor] :
                                                          model->settings.favs[slot];
            if(selected[0]) {
                memcpy(args.run.id, selected, sizeof(args.run.id));
                memcpy(model->running, selected, sizeof(model->running));
                model->stage = StandaloneRunning;
                args.job = StandaloneJobRun;
            } else {
                standalone_begin_pick(model);
            }
        } else {
            handled = false;
        }
        redraw = handled;
    } else {
        handled = false;
    }

    if(args.job == StandaloneJobAssign) {
        args.update.change.slot = slot;
        if(model->settings.version) {
            args.update.active = model->settings.active;
            memcpy(args.update.previous, model->settings.favs[slot], sizeof(args.update.previous));
        }
    }

    // Release the view before starting a worker that will update it.
    view_commit_model(page->view, redraw);
    if(args.job != StandaloneJobNone) standalone_spawn(page, &args);
    return handled;
}

void standalone_page_stop(StandalonePage* page) {
    page->cancel = true;
    page->pending = StandaloneJobNone;
}

static void standalone_exit(void* context) {
    StandalonePage* page = context;
    standalone_page_stop(page);
    StandaloneModel* model = view_get_model(page->view);
    model->accept_result = false;
    view_commit_model(page->view, false);
}

StandalonePage* standalone_page_create(void) {
    StandalonePage* page = calloc(1, sizeof(StandalonePage));
    page->view = view_alloc();
    view_allocate_model(page->view, ViewModelTypeLocking, sizeof(StandaloneModel));
    view_set_context(page->view, page);
    view_set_draw_callback(page->view, standalone_draw);
    view_set_input_callback(page->view, standalone_input);
    view_set_exit_callback(page->view, standalone_exit);
    return page;
}

void standalone_page_start(StandalonePage* page) {
    page->ok_down = false;
    page->pending = standalone_reap(page) ? StandaloneJobNone : StandaloneJobRefresh;
    StandaloneModel* model = view_get_model(page->view);
    model->accept_result = !page->pending;
    model->stage = StandaloneLoading;
    model->notice[0] = 0;
    view_commit_model(page->view, true);
    if(!page->pending) standalone_spawn(page, &(StandaloneJobArgs){.job = StandaloneJobRefresh});
}

void standalone_page_stop_worker(StandalonePage* page) {
    if(!page || !page->worker) return;
    standalone_page_stop(page);
    furi_thread_join(page->worker);
    furi_thread_free(page->worker);
    page->worker = NULL;
}

void standalone_page_free(StandalonePage* page) {
    standalone_page_stop_worker(page);
    view_free(page->view);
    free(page);
}

View* standalone_page_get_view(StandalonePage* page) {
    return page->view;
}
