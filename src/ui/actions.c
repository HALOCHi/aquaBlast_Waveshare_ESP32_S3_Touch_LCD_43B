#include "actions.h"
#include "ui.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

// Идентификаторы всех редактируемых параметров станка
typedef enum {
    PARAM_NONE = 0,
    PARAM_TARGET_PRESSURE
} InputParamId;

typedef struct {
    float        min_val;       // Нижняя допустимая граница
    float        max_val;       // Верхняя допустимая граница
    bool         allow_decimal; // Разрешён ли ввод точки '.'
    uint8_t      max_len;       // Максимальное число символов в поле
    const char * placeholder;   // Подсказка в пустом поле ввода
    const char * fmt;           // Формат вывода числа в Label
} ParamConfig;

// Таблица ограничений и форматов для каждого параметра
static const ParamConfig PARAM_CONFIGS[] = {
    [PARAM_NONE]            = {  0.0f,   0.0f, false, 0, "",            ""     },
    [PARAM_TARGET_PRESSURE] = { 20.0f, 280.0f, false, 3, "20..280 бар", "%.0f" }
};

static lv_obj_t *   prev_screen         = NULL;
static lv_obj_t *   active_target_label = NULL;
static InputParamId active_param        = PARAM_NONE;

// Проверка, является ли строка одиночным допустимым символом ('0'..'9' или '.')
static bool is_single_input_char(const char * txt, bool allow_decimal) {
    if (txt == NULL || txt[0] == '\0' || txt[1] != '\0') return false;
    if (txt[0] >= '0' && txt[0] <= '9') return true;
    if (allow_decimal && txt[0] == '.') return true;
    return false;
}

void action_open_settings_screen(lv_event_t * e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_screen_load(objects.settings_screen);
    }
}

void action_back_to_main_screen(lv_event_t * e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_screen_load(objects.main_screen);
    }
}

void action_open_input_screen(lv_event_t * e) {
    if (lv_event_get_code(e) != LV_EVENT_LONG_PRESSED) return;
    if (objects.txtarea_target_pressure == NULL) return;

    // Берём объект, на который повешен обработчик (надёжно при Event bubble от Label)
    lv_obj_t * target = lv_event_get_current_target_obj(e);

    active_param        = PARAM_NONE;
    active_target_label = NULL;

    if (target == objects.panel_target_pressure) {
        active_param        = PARAM_TARGET_PRESSURE;
        active_target_label = objects.lbl_target_pressure;
    }

    if (active_param == PARAM_NONE) return;

    const ParamConfig * cfg = &PARAM_CONFIGS[active_param];
    prev_screen = lv_screen_active();

    lv_textarea_set_max_length(objects.txtarea_target_pressure, cfg->max_len);
    lv_textarea_set_text(objects.txtarea_target_pressure, "");
    lv_textarea_set_placeholder_text(objects.txtarea_target_pressure, cfg->placeholder);

    // Сбрасываем активное касание, чтобы отпускание пальца не нажало кнопку на input_screen
    lv_indev_t * indev = lv_indev_active();
    if (indev != NULL) {
        lv_indev_wait_release(indev);
    }

    lv_screen_load(objects.input_screen);
}

void action_keypad_event(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * btn       = lv_event_get_current_target_obj(e);

    if (btn == NULL || objects.txtarea_target_pressure == NULL) return;

    // 1. Совмещённая кнопка "СТЕРЕТЬ / НАЗАД"
    if (btn == objects.btn_num_del) {
        if (code == LV_EVENT_SHORT_CLICKED) {
            lv_textarea_delete_char(objects.txtarea_target_pressure);
        } else if (code == LV_EVENT_LONG_PRESSED) {
            active_param = PARAM_NONE;
            lv_indev_t * indev = lv_indev_active();
            if (indev != NULL) {
                lv_indev_wait_release(indev);
            }
            if (prev_screen != NULL) {
                lv_screen_load(prev_screen);
            }
        }
        return;
    }

    // 2. Кнопка "OK" — парсинг, проверка диапазона, обновление и выход
    if (btn == objects.btn_num_ok) {
        if (code != LV_EVENT_CLICKED) return;

        const char * entered_val = lv_textarea_get_text(objects.txtarea_target_pressure);

        if (active_param != PARAM_NONE && active_target_label != NULL &&
            entered_val != NULL && entered_val[0] != '\0') {

            char * endptr = NULL;
            float val = strtof(entered_val, &endptr);

            if (endptr != entered_val && *endptr == '\0') {
                const ParamConfig * cfg = &PARAM_CONFIGS[active_param];

                if (val < cfg->min_val) val = cfg->min_val;
                if (val > cfg->max_val) val = cfg->max_val;

                char formatted[16];
                snprintf(formatted, sizeof(formatted), cfg->fmt, (double)val);
                lv_label_set_text(active_target_label, formatted);
            }
        }

        active_param = PARAM_NONE;
        if (prev_screen != NULL) {
            lv_screen_load(prev_screen);
        }
        return;
    }

    // 3. Цифры "0".."9" и "."
    if (code != LV_EVENT_CLICKED) return;

    lv_obj_t * label = lv_obj_get_child(btn, 0);
    if (label == NULL || !lv_obj_check_type(label, &lv_label_class)) return;

    const char * txt = lv_label_get_text(label);
    bool allow_dec = (active_param != PARAM_NONE) ? PARAM_CONFIGS[active_param].allow_decimal : false;

    if (!is_single_input_char(txt, allow_dec)) return;

    const char * current_text = lv_textarea_get_text(objects.txtarea_target_pressure);

    if (txt[0] == '.') {
        if (strchr(current_text, '.') != NULL) return;
        if (current_text[0] == '\0') {
            lv_textarea_add_text(objects.txtarea_target_pressure, "0.");
            return;
        }
    }

    if (current_text[0] == '0' && current_text[1] == '\0' && txt[0] != '.') {
        lv_textarea_set_text(objects.txtarea_target_pressure, txt);
        return;
    }

    lv_textarea_add_text(objects.txtarea_target_pressure, txt);
}