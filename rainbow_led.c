#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <stdlib.h>

typedef enum {
    EventTypeKey,
    EventTypeTick,
} EventType;

typedef struct {
    EventType type;
    InputEvent input;
} AppEvent;

typedef enum {
    ScreenMenu = 0,
    ScreenLed,
    ScreenSettings,
    ScreenCredits,
} AppScreen;

typedef struct {
    AppScreen screen;
    uint8_t menu_index;
    uint8_t settings_index;
    bool is_active;
    uint8_t effect;
    uint16_t hue;
    uint16_t phase;
    uint8_t speed;
    uint8_t brightness;
    uint8_t vibro_power;
    bool double_vibro;
    uint8_t vibro_step;
    FuriString* text_buf;
} AppState;

static const char* get_effect_name(uint8_t effect) {
    switch(effect) {
    case 0:
        return "Rainbow";
    case 1:
        return "Police";
    case 2:
        return "Breathing";
    case 3:
        return "Strobe";
    case 4:
        return "Solid Color";
    case 5:
        return "Fire";
    case 6:
        return "SOS Signal";
    case 7:
        return "Cyberpunk";
    case 8:
        return "Heartbeat";
    case 9:
        return "Lightning";
    case 10:
        return "Matrix";
    case 11:
        return "Sunset";
    case 12:
        return "Ocean";
    case 13:
        return "Disco";
    case 14:
        return "Beacon";
    default:
        return "Rainbow";
    }
}
static uint32_t fast_rand(void) {
    static uint32_t seed = 123456789;
    seed = seed * 1664525UL + 1013904223UL;
    return seed >> 16;
}

static void hsv_to_rgb(uint16_t hue, uint8_t brightness_pct, uint8_t* r, uint8_t* g, uint8_t* b) {
    uint16_t h = hue % 360;
    uint8_t region = h / 60;
    uint8_t remainder = (h % 60) * 255 / 60;
    uint8_t q = 255 - remainder;
    uint8_t t = remainder;
    uint8_t raw_r = 0, raw_g = 0, raw_b = 0;

    if(region == 0) {
        raw_r = 255;
        raw_g = t;
        raw_b = 0;
    } else if(region == 1) {
        raw_r = q;
        raw_g = 255;
        raw_b = 0;
    } else if(region == 2) {
        raw_r = 0;
        raw_g = 255;
        raw_b = t;
    } else if(region == 3) {
        raw_r = 0;
        raw_g = q;
        raw_b = 255;
    } else if(region == 4) {
        raw_r = t;
        raw_g = 0;
        raw_b = 255;
    } else {
        raw_r = 255;
        raw_g = 0;
        raw_b = q;
    }

    *r = (uint16_t)raw_r * brightness_pct / 100;
    *g = (uint16_t)raw_g * brightness_pct / 100;
    *b = (uint16_t)raw_b * brightness_pct / 100;
}

static void set_led_rgb(NotificationApp* notifications, uint8_t r, uint8_t g, uint8_t b) {
    static NotificationMessage msg_r = {.type = NotificationMessageTypeLedRed};
    static NotificationMessage msg_g = {.type = NotificationMessageTypeLedGreen};
    static NotificationMessage msg_b = {.type = NotificationMessageTypeLedBlue};
    static const NotificationSequence seq = {
        &msg_r,
        &msg_g,
        &msg_b,
        &message_do_not_reset,
        NULL,
    };

    msg_r.data.led.value = r;
    msg_g.data.led.value = g;
    msg_b.data.led.value = b;

    notification_message(notifications, &seq);
}

static void start_vibro(AppState* state, NotificationApp* notifications) {
    if(state->vibro_power == 0) return;
    state->vibro_step = 1;
    notification_message(notifications, &sequence_set_vibro_on);
}

static uint8_t triangle_wave(uint16_t phase_1000) {
    uint16_t half = phase_1000 % 1000;
    if(half < 500) return half * 100 / 500;
    return (1000 - half) * 100 / 500;
}
static void update_effect_step(AppState* state, NotificationApp* notifications) {
    uint8_t r = 0, g = 0, b = 0;
    uint8_t max_val = (uint16_t)255 * state->brightness / 100;
    uint16_t p = state->phase;
    uint8_t div = (state->speed >= 11) ? 1 : (12 - state->speed);

    if(state->effect == 0) {
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
        state->hue = (state->hue + state->speed) % 360;
    } else if(state->effect == 1) {
        if((p < 110) || (p >= 190 && p < 300))
            r = max_val;
        else if((p >= 500 && p < 610) || (p >= 690 && p < 800))
            b = max_val;
        state->phase = (p + 12 + state->speed * 10) % 1000;
    } else if(state->effect == 2) {
        uint8_t wave = triangle_wave(p);
        hsv_to_rgb(state->hue, (uint16_t)state->brightness * wave / 100, &r, &g, &b);
        uint16_t step = 5 + state->speed * 5;
        state->phase = (p + step) % 1000;
        if(state->phase < step) state->hue = (state->hue + 45) % 360;
    } else if(state->effect == 3) {
        if(p < 350) {
            r = max_val;
            g = max_val;
            b = max_val;
        }
        state->phase = (p + 40 + state->speed * 35) % 1000;
    } else if(state->effect == 4) {
        hsv_to_rgb(state->hue, state->brightness, &r, &g, &b);
    } else if(state->effect == 5) {
        if((p % div) == 0) {
            uint8_t flicker = 55 + (fast_rand() % 46);
            hsv_to_rgb(fast_rand() % 28, (uint16_t)state->brightness * flicker / 100, &r, &g, &b);
            set_led_rgb(notifications, r, g, b);
        }
        state->phase = (p + 1) % 1000;
        return;
    } else if(state->effect == 6) {
        bool on = (p < 50) || (p >= 90 && p < 140) || (p >= 180 && p < 230) ||
                  (p >= 310 && p < 430) || (p >= 470 && p < 590) || (p >= 630 && p < 750) ||
                  (p >= 810 && p < 860) || (p >= 900 && p < 950);
        if(on) {
            r = max_val;
            g = max_val;
            b = max_val;
        }
        state->phase = (p + 6 + state->speed * 4) % 1000;
    } else if(state->effect == 7) {
        hsv_to_rgb(185 + (130 * triangle_wave(p) / 100), state->brightness, &r, &g, &b);
        state->phase = (p + 6 + state->speed * 6) % 1000;
    } else if(state->effect == 8) {
        uint8_t level = 0;
        if(p < 120)
            level = (p < 60) ? (p * 100 / 60) : ((120 - p) * 100 / 60);
        else if(p >= 180 && p < 320) {
            uint16_t sub = p - 180;
            level = (sub < 70) ? (sub * 75 / 70) : ((140 - sub) * 75 / 70);
        }
        r = (uint16_t)max_val * level / 100;
        state->phase = (p + 10 + state->speed * 8) % 1000;
    } else if(state->effect == 9) {
        if(p == 0 && (fast_rand() % (div + 2)) == 0) state->phase = 1;
        if(state->phase > 0) {
            if(state->phase == 1 || state->phase == 3) {
                r = max_val;
                g = max_val;
                b = max_val;
            }
            state->phase++;
            if(state->phase > 5) state->phase = 0;
        }
    } else if(state->effect == 10) {
        if((p % div) == 0) {
            uint8_t lvl = 20 + (fast_rand() % 81);
            set_led_rgb(notifications, 0, (uint16_t)max_val * lvl / 100, 0);
        }
        state->phase = (p + 1) % 1000;
        return;
    } else if(state->effect == 11) {
        hsv_to_rgb(48 * triangle_wave(p) / 100, state->brightness, &r, &g, &b);
        state->phase = (p + 4 + state->speed * 5) % 1000;
    } else if(state->effect == 12) {
        hsv_to_rgb(175 + (65 * triangle_wave(p) / 100), state->brightness, &r, &g, &b);
        state->phase = (p + 4 + state->speed * 5) % 1000;
    } else if(state->effect == 13) {
        if((p % div) == 0) {
            hsv_to_rgb((fast_rand() % 12) * 30, state->brightness, &r, &g, &b);
            set_led_rgb(notifications, r, g, b);
        }
        state->phase = (p + 1) % 1000;
        return;
    } else if(state->effect == 14) {
        hsv_to_rgb(28, (uint16_t)state->brightness * triangle_wave(p) / 100, &r, &g, &b);
        state->phase = (p + 10 + state->speed * 9) % 1000;
    }

    set_led_rgb(notifications, r, g, b);
}
static void draw_menu_button(Canvas* canvas, uint8_t y, const char* label, bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, 28, y, 72, 12, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, y + 6, AlignCenter, AlignCenter, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 28, y, 72, 12, 2);
        canvas_draw_str_aligned(canvas, 64, y + 6, AlignCenter, AlignCenter, label);
    }
}

static void draw_setting_row(Canvas* canvas, uint8_t y, const char* label, bool selected) {
    if(selected) {
        canvas_draw_rbox(canvas, 10, y, 108, 14, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, y + 7, AlignCenter, AlignCenter, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 10, y, 108, 14, 2);
        canvas_draw_str_aligned(canvas, 64, y + 7, AlignCenter, AlignCenter, label);
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    AppState* state = ctx;
    if(!state || !state->text_buf) return;
    canvas_clear(canvas);

    if(state->screen == ScreenMenu) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 6, AlignCenter, AlignCenter, "Rainbow LED");
        canvas_set_font(canvas, FontSecondary);
        draw_menu_button(canvas, 13, "Start", state->menu_index == 0);
        draw_menu_button(canvas, 27, "Settings", state->menu_index == 1);
        draw_menu_button(canvas, 41, "Credits", state->menu_index == 2);
        canvas_draw_str_aligned(canvas, 64, 59, AlignCenter, AlignCenter, "Version 0.5");
    } else if(state->screen == ScreenSettings) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 8, AlignCenter, AlignCenter, "Settings");
        canvas_set_font(canvas, FontSecondary);

        if(state->vibro_power == 0) {
            furi_string_printf(state->text_buf, "Vibro Power: < OFF >");
        } else {
            furi_string_printf(state->text_buf, "Vibro Power: < %u%% >", state->vibro_power);
        }
        draw_setting_row(
            canvas, 16, furi_string_get_cstr(state->text_buf), state->settings_index == 0);

        const char* dbl_txt = state->double_vibro ? "Double Vibro: < ON >" :
                                                    "Double Vibro: < OFF >";
        draw_setting_row(canvas, 33, dbl_txt, state->settings_index == 1);

        canvas_draw_str_aligned(
            canvas, 64, 56, AlignCenter, AlignCenter, "</> Tune   [Back] Return");
    } else if(state->screen == ScreenCredits) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 7, AlignCenter, AlignCenter, "TikTok");
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, "@Floppa_King_Really");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignCenter, "(Made with Google AI)");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "[Back] Return");
    } else if(state->screen == ScreenLed) {
        canvas_set_font(canvas, FontPrimary);
        furi_string_printf(state->text_buf, "< %s >", get_effect_name(state->effect));
        canvas_draw_str_aligned(
            canvas, 64, 10, AlignCenter, AlignCenter, furi_string_get_cstr(state->text_buf));

        canvas_set_font(canvas, FontSecondary);
        furi_string_printf(
            state->text_buf, "[%u/15] %s", state->effect + 1, state->is_active ? "ON" : "OFF");
        canvas_draw_str_aligned(
            canvas, 64, 25, AlignCenter, AlignCenter, furi_string_get_cstr(state->text_buf));

        if(state->effect == 4) {
            furi_string_printf(
                state->text_buf, "Hue: %u   Bright: %u%%", state->hue, state->brightness);
        } else {
            furi_string_printf(
                state->text_buf, "Speed: %u   Bright: %u%%", state->speed, state->brightness);
        }
        canvas_draw_str_aligned(
            canvas, 64, 39, AlignCenter, AlignCenter, furi_string_get_cstr(state->text_buf));
        canvas_draw_str_aligned(
            canvas, 64, 54, AlignCenter, AlignCenter, "[OK] On/Off   Hold </> Mode");
    }
}
static void input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* queue = ctx;
    AppEvent event = {.type = EventTypeKey, .input = *input_event};
    furi_message_queue_put(queue, &event, FuriWaitForever);
}

static void timer_callback(void* ctx) {
    FuriMessageQueue* queue = ctx;
    AppEvent event = {.type = EventTypeTick};
    furi_message_queue_put(queue, &event, 0);
}

int32_t rainbow_led_app(void* p) {
    UNUSED(p);
    AppState* state = malloc(sizeof(AppState));
    state->screen = ScreenMenu;
    state->menu_index = 0;
    state->settings_index = 0;
    state->is_active = false;
    state->effect = 0;
    state->hue = 0;
    state->phase = 0;
    state->speed = 4;
    state->brightness = 100;
    state->vibro_power = 60;
    state->double_vibro = true;
    state->vibro_step = 0;
    state->text_buf = furi_string_alloc();

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(AppEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, state);
    view_port_input_callback_set(view_port, input_callback, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);
    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);

    FuriTimer* timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, queue);
    furi_timer_start(timer, furi_ms_to_ticks(30));

    AppEvent event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(queue, &event, FuriWaitForever) == FuriStatusOk) {
            if(event.type == EventTypeKey) {
                if(state->screen == ScreenMenu && event.input.type == InputTypeShort) {
                    if(event.input.key == InputKeyUp)
                        state->menu_index = (state->menu_index + 2) % 3;
                    else if(event.input.key == InputKeyDown)
                        state->menu_index = (state->menu_index + 1) % 3;
                    else if(event.input.key == InputKeyOk) {
                        if(state->menu_index == 0)
                            state->screen = ScreenLed;
                        else if(state->menu_index == 1)
                            state->screen = ScreenSettings;
                        else
                            state->screen = ScreenCredits;
                    } else if(event.input.key == InputKeyBack)
                        running = false;
                    view_port_update(view_port);
                } else if(state->screen == ScreenSettings && event.input.type == InputTypeShort) {
                    if(event.input.key == InputKeyUp || event.input.key == InputKeyDown) {
                        state->settings_index = (state->settings_index == 0) ? 1 : 0;
                    } else if(event.input.key == InputKeyRight) {
                        if(state->settings_index == 0 && state->vibro_power < 100) {
                            state->vibro_power += 10;
                            start_vibro(state, notifications);
                        } else if(state->settings_index == 1) {
                            state->double_vibro = !state->double_vibro;
                            start_vibro(state, notifications);
                        }
                    } else if(event.input.key == InputKeyLeft) {
                        if(state->settings_index == 0 && state->vibro_power > 0) {
                            state->vibro_power -= 10;
                            start_vibro(state, notifications);
                        } else if(state->settings_index == 1) {
                            state->double_vibro = !state->double_vibro;
                            start_vibro(state, notifications);
                        }
                    } else if(event.input.key == InputKeyBack) {
                        state->screen = ScreenMenu;
                    }
                    view_port_update(view_port);
                } else if(
                    state->screen == ScreenCredits && event.input.type == InputTypeShort &&
                    event.input.key == InputKeyBack) {
                    state->screen = ScreenMenu;
                    view_port_update(view_port);
                } else if(state->screen == ScreenLed) {
                    if(event.input.type == InputTypeShort) {
                        if(event.input.key == InputKeyOk) {
                            state->is_active = !state->is_active;
                            if(!state->is_active)
                                notification_message(notifications, &sequence_reset_rgb);
                        } else if(event.input.key == InputKeyBack) {
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            state->screen = ScreenMenu;
                        } else if(event.input.key == InputKeyRight) {
                            if(state->effect == 4)
                                state->hue = (state->hue + 10) % 360;
                            else if(state->speed < 10)
                                state->speed++;
                        } else if(event.input.key == InputKeyLeft) {
                            if(state->effect == 4)
                                state->hue = (state->hue + 350) % 360;
                            else if(state->speed > 1)
                                state->speed--;
                        }
                        view_port_update(view_port);
                    }
                    if(event.input.type == InputTypeLong) {
                        if(event.input.key == InputKeyRight) {
                            state->effect = (state->effect + 1) % 15;
                            state->phase = 0;
                            if(state->effect == 4) state->hue = 0;
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            start_vibro(state, notifications);
                            view_port_update(view_port);
                        } else if(event.input.key == InputKeyLeft) {
                            state->effect = (state->effect + 14) % 15;
                            state->phase = 0;
                            if(state->effect == 4) state->hue = 0;
                            state->is_active = false;
                            notification_message(notifications, &sequence_reset_rgb);
                            start_vibro(state, notifications);
                            view_port_update(view_port);
                        }
                    }
                    if(event.input.type == InputTypeShort || event.input.type == InputTypeRepeat) {
                        if(event.input.key == InputKeyUp && state->brightness < 100)
                            state->brightness += 10;
                        else if(event.input.key == InputKeyDown && state->brightness > 10)
                            state->brightness -= 10;
                        view_port_update(view_port);
                    }
                }
            } else if(event.type == EventTypeTick) {
                if(state->vibro_step > 0) {
                    uint8_t pulse_ticks = (state->vibro_power <= 30) ? 1 :
                                          (state->vibro_power <= 70) ? 2 :
                                                                       3;
                    if(state->vibro_step == pulse_ticks) {
                        notification_message(notifications, &sequence_reset_vibro);
                        if(!state->double_vibro)
                            state->vibro_step = 0;
                        else
                            state->vibro_step++;
                    } else if(state->double_vibro && state->vibro_step == pulse_ticks + 2) {
                        notification_message(notifications, &sequence_set_vibro_on);
                        state->vibro_step++;
                    } else if(state->double_vibro && state->vibro_step == pulse_ticks * 2 + 2) {
                        notification_message(notifications, &sequence_reset_vibro);
                        state->vibro_step = 0;
                    } else {
                        state->vibro_step++;
                    }
                }
                if(state->screen == ScreenLed && state->is_active) {
                    update_effect_step(state, notifications);
                }
            }
        }
    }

    furi_timer_stop(timer);
    furi_timer_free(timer);
    notification_message(notifications, &sequence_reset_vibro);
    notification_message(notifications, &sequence_reset_rgb);
    furi_record_close(RECORD_NOTIFICATION);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(queue);
    furi_string_free(state->text_buf);
    free(state);
    return 0;
}
