#include "styles.h"
#include "images.h"
#include "fonts.h"

#include "ui.h"
#include "screens.h"

//
// Style: panel_box
//

void init_style_panel_box_MAIN_DEFAULT(lv_style_t *style) {
    lv_style_set_bg_color(style, lv_color_hex(0x0d0f11));
    lv_style_set_bg_opa(style, 255);
    lv_style_set_border_color(style, lv_color_hex(0xbad700));
    lv_style_set_border_width(style, 3);
    lv_style_set_border_opa(style, 255);
    lv_style_set_pad_top(style, 0);
    lv_style_set_pad_bottom(style, 0);
    lv_style_set_pad_left(style, 0);
    lv_style_set_pad_right(style, 0);
    lv_style_set_radius(style, 10);
};

lv_style_t *get_style_panel_box_MAIN_DEFAULT() {
    static lv_style_t *style;
    if (!style) {
        style = (lv_style_t *)lv_malloc(sizeof(lv_style_t));
        lv_style_init(style);
        init_style_panel_box_MAIN_DEFAULT(style);
    }
    return style;
};

void add_style_panel_box(lv_obj_t *obj) {
    (void)obj;
    lv_obj_add_style(obj, get_style_panel_box_MAIN_DEFAULT(), LV_PART_MAIN | LV_STATE_DEFAULT);
};

void remove_style_panel_box(lv_obj_t *obj) {
    (void)obj;
    lv_obj_remove_style(obj, get_style_panel_box_MAIN_DEFAULT(), LV_PART_MAIN | LV_STATE_DEFAULT);
};

//
// Style: default_label_bicubik
//

void init_style_default_label_bicubik_MAIN_DEFAULT(lv_style_t *style) {
    lv_style_set_text_font(style, &ui_font_bicubik_30);
    lv_style_set_text_color(style, lv_color_hex(0xffffff));
};

lv_style_t *get_style_default_label_bicubik_MAIN_DEFAULT() {
    static lv_style_t *style;
    if (!style) {
        style = (lv_style_t *)lv_malloc(sizeof(lv_style_t));
        lv_style_init(style);
        init_style_default_label_bicubik_MAIN_DEFAULT(style);
    }
    return style;
};

void add_style_default_label_bicubik(lv_obj_t *obj) {
    (void)obj;
    lv_obj_add_style(obj, get_style_default_label_bicubik_MAIN_DEFAULT(), LV_PART_MAIN | LV_STATE_DEFAULT);
};

void remove_style_default_label_bicubik(lv_obj_t *obj) {
    (void)obj;
    lv_obj_remove_style(obj, get_style_default_label_bicubik_MAIN_DEFAULT(), LV_PART_MAIN | LV_STATE_DEFAULT);
};

//
// Style: btn_green
//

void add_style_btn_green(lv_obj_t *obj) {
    (void)obj;
};

void remove_style_btn_green(lv_obj_t *obj) {
    (void)obj;
};

//
//
//

void add_style(lv_obj_t *obj, int32_t styleIndex) {
    typedef void (*AddStyleFunc)(lv_obj_t *obj);
    static const AddStyleFunc add_style_funcs[] = {
        add_style_panel_box,
        add_style_default_label_bicubik,
        add_style_btn_green,
    };
    add_style_funcs[styleIndex](obj);
}

void remove_style(lv_obj_t *obj, int32_t styleIndex) {
    typedef void (*RemoveStyleFunc)(lv_obj_t *obj);
    static const RemoveStyleFunc remove_style_funcs[] = {
        remove_style_panel_box,
        remove_style_default_label_bicubik,
        remove_style_btn_green,
    };
    remove_style_funcs[styleIndex](obj);
}