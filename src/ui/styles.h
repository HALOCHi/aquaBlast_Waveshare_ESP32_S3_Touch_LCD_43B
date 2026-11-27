#ifndef EEZ_LVGL_UI_STYLES_H
#define EEZ_LVGL_UI_STYLES_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Style: panel_box
lv_style_t *get_style_panel_box_MAIN_DEFAULT();
void add_style_panel_box(lv_obj_t *obj);
void remove_style_panel_box(lv_obj_t *obj);

// Style: default_label_bicubik
lv_style_t *get_style_default_label_bicubik_MAIN_DEFAULT();
void add_style_default_label_bicubik(lv_obj_t *obj);
void remove_style_default_label_bicubik(lv_obj_t *obj);

// Style: btn_green
void add_style_btn_green(lv_obj_t *obj);
void remove_style_btn_green(lv_obj_t *obj);

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_STYLES_H*/