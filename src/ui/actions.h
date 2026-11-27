#ifndef EEZ_LVGL_UI_EVENTS_H
#define EEZ_LVGL_UI_EVENTS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void action_open_input_screen(lv_event_t * e);
extern void action_back_to_main_screen(lv_event_t * e);
extern void action_open_settings_screen(lv_event_t * e);
extern void action_keypad_event(lv_event_t * e);

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_EVENTS_H*/