#include <Arduino.h>
#include <Wire.h>
#include <lvgl.h>
#include <Preferences.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_cache.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "freertos/semphr.h"
#include "ui/ui.h"

// ================= ДИАГНОСТИКА (отключи в 0 после проверки) =================
#define ENABLE_PROFILER   1

// ================= НАСТРОЙКИ ЭКРАНА WAVESHARE 4.3B (SKU: 28141) =================
#define PHYS_WIDTH        800
#define PHYS_HEIGHT       480
#define LOGICAL_WIDTH     480
#define LOGICAL_HEIGHT    800

// 1 = 90° по часовой, 3 = 270°
#define PORTRAIT_ROTATION 1

#define I2C_SDA_PIN       8
#define I2C_SCL_PIN       9
#define TOUCH_INT_PIN     4

#define CH422G_REG_MODE   0x24
#define CH422G_REG_OUT    0x38
#define EXIO_TP_RST       (1 << 1)
#define EXIO_LCD_BL       (1 << 2)
#define EXIO_LCD_RST      (1 << 3)
#define EXIO_SD_CS        (1 << 4)

// Буфер LVGL во внутренней DMA-памяти: 480 * 64 * 2 = 60 КБ (кратно 16)
#define DRAW_BUF_LINES    64
static uint16_t *lvgl_draw_buf = NULL;

// Два аппаратных видеобуфера RGB-панели в PSRAM
static esp_lcd_panel_handle_t panel_handle = NULL;
static uint16_t *fbs[2] = { NULL, NULL };
static uint8_t   front_idx = 0;
static uint8_t   back_idx  = 1;

static SemaphoreHandle_t sem_vsync_end = NULL;
static SemaphoreHandle_t sem_gui_ready = NULL;

// Состояние гибридного рендера (flip только при смене экрана, partial — сразу в front_fb)
static lv_obj_t * last_rendered_screen = NULL;
static bool       frame_in_progress    = false;
static bool       frame_use_back_fb    = false;
static int32_t    frame_dirty_ry1      = PHYS_HEIGHT;
static int32_t    frame_dirty_ry2      = -1;

static uint8_t gt911_addr = 0x5D;

#if ENABLE_PROFILER
static int64_t  prof_refr_start_us = 0;
static int64_t  prof_rot_us        = 0;
static int64_t  prof_sync_us       = 0;
static uint32_t prof_pixels        = 0;
static uint16_t prof_chunks        = 0;
#endif

// ================= БЛОК ПЕРЕМЕННЫХ И ЛОГИКИ ОБРАТНОГО ТАЙМЕРА =================
Preferences prefs;
constexpr int32_t DEFAULT_SERVICE_TIME_SEC = (74 * 3600) + (12 * 60) + 45;
int32_t  remainingSeconds = DEFAULT_SERVICE_TIME_SEC;
uint32_t lastSecondTickMs = 0;
bool     timerUiDirty     = true;

void updateServiceTimerUI() {
    if (objects.lbl_service_timer == NULL) return;

    if (remainingSeconds > 0) {
        uint32_t hours = remainingSeconds / 3600;
        uint32_t mins  = (remainingSeconds % 3600) / 60;
        uint32_t secs  = remainingSeconds % 60;
        lv_label_set_text_fmt(objects.lbl_service_timer, "%02lu:%02lu:%02lu", hours, mins, secs);
    } else {
        lv_label_set_text(objects.lbl_service_timer, "00:00:00");
    }
    timerUiDirty = false;
}

// ================= 1. РАСШИРИТЕЛЬ CH422G И ИНИЦИАЛИЗАЦИЯ ТАЧА =================
static void ch422g_write(uint8_t reg_addr, uint8_t value) {
    Wire.beginTransmission(reg_addr);
    Wire.write(value);
    Wire.endTransmission();
}

static void init_board_peripherals() {
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 400000);
    Wire.setTimeOut(10);

    ch422g_write(CH422G_REG_MODE, 0x01);

    pinMode(TOUCH_INT_PIN, OUTPUT);
    digitalWrite(TOUCH_INT_PIN, LOW);

    ch422g_write(CH422G_REG_OUT, EXIO_SD_CS);
    delay(20);

    ch422g_write(CH422G_REG_OUT, EXIO_TP_RST | EXIO_LCD_BL | EXIO_LCD_RST | EXIO_SD_CS);
    delay(60);

    pinMode(TOUCH_INT_PIN, INPUT);

    Wire.beginTransmission(0x5D);
    if (Wire.endTransmission() == 0) {
        gt911_addr = 0x5D;
    } else {
        Wire.beginTransmission(0x14);
        if (Wire.endTransmission() == 0) {
            gt911_addr = 0x14;
        }
    }
    Serial.printf("GT911 найден по адресу: 0x%02X\n", gt911_addr);
}

// ================= 2. ИНИЦИАЛИЗАЦИЯ RGB-ДИСПЛЕЯ =================
static bool IRAM_ATTR on_frame_finish_cb(esp_lcd_panel_handle_t panel,
                                         const esp_lcd_rgb_panel_event_data_t *edata,
                                         void *user_ctx) {
    BaseType_t high_task_awoken = pdFALSE;
    if (xSemaphoreTakeFromISR(sem_gui_ready, &high_task_awoken) == pdTRUE) {
        xSemaphoreGiveFromISR(sem_vsync_end, &high_task_awoken);
    }
    return high_task_awoken == pdTRUE;
}

static bool init_rgb_display() {
    sem_vsync_end = xSemaphoreCreateBinary();
    sem_gui_ready = xSemaphoreCreateBinary();

    esp_lcd_rgb_panel_config_t panel_config = {};
    panel_config.clk_src = LCD_CLK_SRC_DEFAULT;

    panel_config.timings.pclk_hz           = 16 * 1000 * 1000;
    panel_config.timings.h_res             = PHYS_WIDTH;
    panel_config.timings.v_res             = PHYS_HEIGHT;
    panel_config.timings.hsync_pulse_width = 4;
    panel_config.timings.hsync_back_porch  = 8;
    panel_config.timings.hsync_front_porch = 8;
    panel_config.timings.vsync_pulse_width = 4;
    panel_config.timings.vsync_back_porch  = 8;
    panel_config.timings.vsync_front_porch = 8;
    panel_config.timings.flags.pclk_active_neg = 1;

    panel_config.data_width            = 16;
    panel_config.bits_per_pixel        = 16;
    panel_config.num_fbs               = 2;
    panel_config.bounce_buffer_size_px = PHYS_WIDTH * 10;
    panel_config.sram_trans_align      = 4;
    panel_config.psram_trans_align     = 64;

    panel_config.hsync_gpio_num = 46;
    panel_config.vsync_gpio_num = 3;
    panel_config.de_gpio_num    = 5;
    panel_config.pclk_gpio_num  = 7;
    panel_config.disp_gpio_num  = -1;

    const int rgb_pins[16] = {
        14, 38, 18, 17, 10,
        39, 0,  45, 48, 47, 21,
        1,  2,  42, 41, 40
    };
    for (int i = 0; i < 16; i++) {
        panel_config.data_gpio_nums[i] = rgb_pins[i];
    }

    panel_config.flags.fb_in_psram = 1;

    if (esp_lcd_new_rgb_panel(&panel_config, &panel_handle) != ESP_OK) return false;

    esp_lcd_rgb_panel_event_callbacks_t cbs = {};
    cbs.on_bounce_frame_finish = on_frame_finish_cb;
    if (esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &cbs, NULL) != ESP_OK) return false;

    if (esp_lcd_panel_reset(panel_handle) != ESP_OK) return false;
    if (esp_lcd_panel_init(panel_handle) != ESP_OK) return false;

    void *fb0 = NULL, *fb1 = NULL;
    if (esp_lcd_rgb_panel_get_frame_buffer(panel_handle, 2, &fb0, &fb1) != ESP_OK) return false;
    fbs[0] = (uint16_t *)fb0;
    fbs[1] = (uint16_t *)fb1;

    size_t fb_bytes = PHYS_WIDTH * PHYS_HEIGHT * sizeof(uint16_t);
    memset(fbs[0], 0, fb_bytes);
    memset(fbs[1], 0, fb_bytes);
    esp_cache_msync(fbs[0], fb_bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    esp_cache_msync(fbs[1], fb_bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);

    front_idx = 0;
    back_idx  = 1;
    return true;
}

// ================= 3. ПРОФАЙЛЕР И ГИБРИДНЫЙ DISPLAY_FLUSH_CB =================
#if ENABLE_PROFILER
static void disp_prof_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_REFR_START) {
        prof_refr_start_us = esp_timer_get_time();
        prof_rot_us  = 0;
        prof_sync_us = 0;
        prof_pixels  = 0;
        prof_chunks  = 0;
    } else if (code == LV_EVENT_REFR_READY && prof_chunks > 0) {
        int64_t total_us = esp_timer_get_time() - prof_refr_start_us;
        if (total_us > 15000) {
            int64_t lvgl_us = total_us - prof_rot_us - prof_sync_us;
            if (lvgl_us < 0) lvgl_us = 0;
            Serial.printf("[PROF] total=%lldms (lvgl=%lldms, rot=%lldms, sync=%lldms) px=%lu chunks=%u mode=%s\n",
                          total_us / 1000, lvgl_us / 1000, prof_rot_us / 1000, prof_sync_us / 1000,
                          (unsigned long)prof_pixels, prof_chunks,
                          frame_use_back_fb ? "FLIP" : "DIRECT");
        }
    }
}
#endif

static void display_flush_cb(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map) {
    if (!frame_in_progress) {
        frame_in_progress = true;
        // Скрытый буфер + переключение используем ТОЛЬКО при смене экрана
        frame_use_back_fb = (lv_screen_active() != last_rendered_screen);
        frame_dirty_ry1   = PHYS_HEIGHT;
        frame_dirty_ry2   = -1;
    }

#if ENABLE_PROFILER
    int64_t t0 = esp_timer_get_time();
#endif

    const uint16_t *src = (const uint16_t *)px_map;
    uint16_t *dst_fb    = frame_use_back_fb ? fbs[back_idx] : fbs[front_idx];

    const int32_t w = lv_area_get_width(area);
    const int32_t h = lv_area_get_height(area);

    uint16_t tile[16][16];
    int32_t ry1, ry2;

#if PORTRAIT_ROTATION == 1
    ry1 = (PHYS_HEIGHT - 1) - area->x2;
    ry2 = (PHYS_HEIGHT - 1) - area->x1;

    for (int32_t ly0 = 0; ly0 < h; ly0 += 16) {
        const int32_t bh = (ly0 + 16 <= h) ? 16 : (h - ly0);
        const int32_t base_px = area->y1 + ly0;

        for (int32_t lx0 = 0; lx0 < w; lx0 += 16) {
            const int32_t bw = (lx0 + 16 <= w) ? 16 : (w - lx0);
            const int32_t base_py = (PHYS_HEIGHT - 1) - (area->x1 + lx0 + bw - 1);

            for (int32_t ty = 0; ty < bh; ty++) {
                const uint16_t *src_row = src + (ly0 + ty) * w + lx0;
                for (int32_t tx = 0; tx < bw; tx++) {
                    tile[(bw - 1) - tx][ty] = src_row[tx];
                }
            }

            const size_t copy_bytes = (size_t)bh * sizeof(uint16_t);
            for (int32_t r = 0; r < bw; r++) {
                memcpy(&dst_fb[(base_py + r) * PHYS_WIDTH + base_px], tile[r], copy_bytes);
            }
        }
    }
#else
    ry1 = area->x1;
    ry2 = area->x2;

    for (int32_t ly0 = 0; ly0 < h; ly0 += 16) {
        const int32_t bh = (ly0 + 16 <= h) ? 16 : (h - ly0);
        const int32_t base_px = (PHYS_WIDTH - 1) - (area->y1 + ly0 + bh - 1);

        for (int32_t lx0 = 0; lx0 < w; lx0 += 16) {
            const int32_t bw = (lx0 + 16 <= w) ? 16 : (w - lx0);
            const int32_t base_py = area->x1 + lx0;

            for (int32_t ty = 0; ty < bh; ty++) {
                const uint16_t *src_row = src + (ly0 + ty) * w + lx0;
                const int32_t col = (bh - 1) - ty;
                for (int32_t tx = 0; tx < bw; tx++) {
                    tile[tx][col] = src_row[tx];
                }
            }

            const size_t copy_bytes = (size_t)bh * sizeof(uint16_t);
            for (int32_t r = 0; r < bw; r++) {
                memcpy(&dst_fb[(base_py + r) * PHYS_WIDTH + base_px], tile[r], copy_bytes);
            }
        }
    }
#endif

    if (ry1 < frame_dirty_ry1) frame_dirty_ry1 = ry1;
    if (ry2 > frame_dirty_ry2) frame_dirty_ry2 = ry2;

#if ENABLE_PROFILER
    int64_t t1 = esp_timer_get_time();
    prof_rot_us += (t1 - t0);
    prof_pixels += (uint32_t)w * (uint32_t)h;
    prof_chunks++;
#endif

    if (lv_display_flush_is_last(disp)) {
#if ENABLE_PROFILER
        int64_t ts0 = esp_timer_get_time();
#endif
        if (frame_use_back_fb) {
            // Смена экрана: мгновенное переключение готового буфера без шторки
            esp_lcd_panel_draw_bitmap(panel_handle, 0, 0, PHYS_WIDTH, PHYS_HEIGHT, fbs[back_idx]);

            xSemaphoreTake(sem_vsync_end, 0);
            xSemaphoreGive(sem_gui_ready);
            xSemaphoreTake(sem_vsync_end, pdMS_TO_TICKS(35));

            uint8_t old_front = front_idx;
            front_idx = back_idx;
            back_idx  = old_front;
            last_rendered_screen = lv_screen_active();
        } else if (frame_dirty_ry2 >= frame_dirty_ry1) {
            // Частичное обновление на текущем экране: сбрасываем кэш ТОЛЬКО затронутых строк
            // Никакого ожидания VSYNC и никакого копирования PSRAM -> PSRAM!
            uintptr_t start = (uintptr_t)&fbs[front_idx][frame_dirty_ry1 * PHYS_WIDTH] & ~(uintptr_t)63;
            uintptr_t end   = ((uintptr_t)&fbs[front_idx][(frame_dirty_ry2 + 1) * PHYS_WIDTH] + 63) & ~(uintptr_t)63;
            esp_cache_msync((void *)start, (size_t)(end - start), ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        }

#if ENABLE_PROFILER
        prof_sync_us += (esp_timer_get_time() - ts0);
#endif
        frame_in_progress = false;
    }

    lv_display_flush_ready(disp);
}

// ================= 4. ЧТЕНИЕ ТАЧСКРИНА GT911 (100 Гц) =================
static bool gt911_read_reg(uint16_t reg, uint8_t *buf, uint8_t len) {
    Wire.beginTransmission(gt911_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(gt911_addr, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}

static void gt911_write_reg(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(gt911_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(val);
    Wire.endTransmission();
}

static void touch_read_cb(lv_indev_t * indev, lv_indev_data_t * data) {
    static bool     last_pressed  = false;
    static int32_t  last_x        = 0;
    static int32_t  last_y        = 0;
    static uint32_t last_touch_ms = 0;

    bool prev_pressed = last_pressed;
    uint8_t status = 0;

    if (gt911_read_reg(0x814E, &status, 1) && (status & 0x80)) {
        uint8_t points = status & 0x0F;
        if (points > 0 && points <= 5) {
            uint8_t raw[4];
            if (gt911_read_reg(0x8150, raw, 4)) {
                int32_t rx = (int32_t)(raw[0] | (raw[1] << 8));
                int32_t ry = (int32_t)(raw[2] | (raw[3] << 8));

#if PORTRAIT_ROTATION == 1
                last_x = (PHYS_HEIGHT - 1) - ry;
                last_y = rx;
#else
                last_x = ry;
                last_y = (PHYS_WIDTH - 1) - rx;
#endif
                last_x = constrain(last_x, 0, LOGICAL_WIDTH - 1);
                last_y = constrain(last_y, 0, LOGICAL_HEIGHT - 1);
                last_pressed  = true;
                last_touch_ms = millis();
            }
        } else {
            last_pressed = false;
        }
        gt911_write_reg(0x814E, 0x00);
    } else if (last_pressed && (millis() - last_touch_ms > 80)) {
        last_pressed = false;
    }

#if ENABLE_PROFILER
    if (last_pressed != prev_pressed) {
        Serial.printf("[TOUCH] %lu ms: %s (%ld, %ld)\n",
                      (unsigned long)millis(),
                      last_pressed ? "PRESS" : "RELEASE",
                      (long)last_x, (long)last_y);
    }
#endif

    data->state   = last_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->point.x = last_x;
    data->point.y = last_y;
}

static uint32_t my_tick_cb(void) {
    return (uint32_t)millis();
}

// ================= 5. SETUP И ГЛАВНЫЙ ЦИКЛ =================
void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("Инициализация Waveshare 4.3B (Hybrid Direct/Flip + DMA SRAM)...");

    init_board_peripherals();

    size_t buffer_size = LOGICAL_WIDTH * DRAW_BUF_LINES * sizeof(uint16_t);
    lvgl_draw_buf = (uint16_t *)heap_caps_malloc(buffer_size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    if (lvgl_draw_buf == NULL) {
        Serial.println("ПРЕДУПРЕЖДЕНИЕ: Не хватило DMA SRAM, откат в PSRAM...");
        lvgl_draw_buf = (uint16_t *)heap_caps_malloc(buffer_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (lvgl_draw_buf == NULL) {
        Serial.println("КРИТИЧЕСКАЯ ОШИБКА: Нет памяти под буфер LVGL!");
        while (1) delay(1000);
    }

    if (!init_rgb_display()) {
        Serial.println("КРИТИЧЕСКАЯ ОШИБКА: Не удалось запустить RGB-дисплей!");
        while (1) delay(1000);
    }

    lv_init();
    lv_tick_set_cb(my_tick_cb);

    lv_display_t * disp = lv_display_create(LOGICAL_WIDTH, LOGICAL_HEIGHT);
    lv_display_set_buffers(disp, lvgl_draw_buf, NULL, buffer_size, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, display_flush_cb);

#if ENABLE_PROFILER
    lv_display_add_event_cb(disp, disp_prof_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(disp, disp_prof_cb, LV_EVENT_REFR_READY, NULL);
#endif

    lv_indev_t * indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);
    lv_indev_set_display(indev, disp);

    lv_timer_t * indev_timer = lv_indev_get_read_timer(indev);
    if (indev_timer != NULL) {
        lv_timer_set_period(indev_timer, 10);
    }

    ui_init();

    prefs.begin("aquablast", false);
    remainingSeconds = prefs.getInt("srv_sec", DEFAULT_SERVICE_TIME_SEC);
    updateServiceTimerUI();
    lastSecondTickMs = millis();

    Serial.println("Интерфейс 480x800 успешно запущен!");
}

void loop() {
    uint32_t wait_ms = lv_timer_handler();
    ui_tick();

    uint32_t now = millis();
    if (now - lastSecondTickMs >= 1000) {
        lastSecondTickMs += 1000;

        if (remainingSeconds > 0) {
            remainingSeconds--;
            timerUiDirty = true;

            if (remainingSeconds % 60 == 0) {
                prefs.putInt("srv_sec", remainingSeconds);
            }
        }
    }

    // Обновляем таймер только если его экран сейчас активен (не привязано к имени экрана)
    if (timerUiDirty &&
        objects.lbl_service_timer != NULL &&
        lv_obj_get_screen(objects.lbl_service_timer) == lv_screen_active()) {
        updateServiceTimerUI();
    }

    delay(wait_ms > 2 ? 2 : 1);
}