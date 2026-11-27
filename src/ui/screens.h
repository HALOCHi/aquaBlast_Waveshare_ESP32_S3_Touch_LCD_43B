#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_MAIN_SCREEN = 1,
    SCREEN_ID_SETTINGS_SCREEN = 2,
    SCREEN_ID_INPUT_SCREEN = 3,
    _SCREEN_ID_LAST = 3
};

typedef struct _objects_t {
    lv_obj_t *main_screen;
    lv_obj_t *settings_screen;
    lv_obj_t *input_screen;
    lv_obj_t *panel_status;
    lv_obj_t *lbl_status;
    lv_obj_t *panel_actual_pressure;
    lv_obj_t *lbl_acctual_pressure;
    lv_obj_t *panel_target_pressure;
    lv_obj_t *lbl_target_pressure;
    lv_obj_t *panel_timer;
    lv_obj_t *lbl_service_timer;
    lv_obj_t *panel_temp;
    lv_obj_t *panel_return_pressure;
    lv_obj_t *lbl_acctual_pressure_1;
    lv_obj_t *btn_settings;
    lv_obj_t *obj0;
    lv_obj_t *btn_start_stop;
    lv_obj_t *obj1;
    lv_obj_t *btn_back_to_main;
    lv_obj_t *panel_hpa_fact;
    lv_obj_t *actual_hpa_time;
    lv_obj_t *panel_hpa_fact_12;
    lv_obj_t *actual_hpa_time_1;
    lv_obj_t *panel_hpa_fact_1;
    lv_obj_t *actual_hpa_time_3;
    lv_obj_t *panel_hpa_fact_2;
    lv_obj_t *actual_hpa_time_2;
    lv_obj_t *panel_hpa_fact_13;
    lv_obj_t *actual_hpa_time_4;
    lv_obj_t *panel_hpa_fact_3;
    lv_obj_t *actual_hpa_time_5;
    lv_obj_t *panel_hpa_fact_4;
    lv_obj_t *actual_hpa_time_6;
    lv_obj_t *panel_hpa_fact_14;
    lv_obj_t *actual_hpa_time_7;
    lv_obj_t *panel_hpa_fact_5;
    lv_obj_t *actual_hpa_time_8;
    lv_obj_t *panel_hpa_fact_6;
    lv_obj_t *actual_hpa_time_9;
    lv_obj_t *panel_hpa_fact_15;
    lv_obj_t *actual_hpa_time_10;
    lv_obj_t *panel_hpa_fact_7;
    lv_obj_t *actual_hpa_time_11;
    lv_obj_t *txtarea_target_pressure;
    lv_obj_t *obj2;
    lv_obj_t *obj3;
    lv_obj_t *obj4;
    lv_obj_t *obj5;
    lv_obj_t *obj6;
    lv_obj_t *obj7;
    lv_obj_t *obj8;
    lv_obj_t *obj9;
    lv_obj_t *obj10;
    lv_obj_t *obj11;
    lv_obj_t *btn_num_del;
    lv_obj_t *btn_num_ok;
    lv_obj_t *obj12;
} objects_t;

extern objects_t objects;

void create_screen_main_screen();
void tick_screen_main_screen();

void create_screen_settings_screen();
void tick_screen_settings_screen();

void create_screen_input_screen();
void tick_screen_input_screen();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/