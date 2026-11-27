#include "maintenance.h"
#include <Preferences.h>
#include <stdio.h>
#include <math.h>

static Preferences s_prefs;
static bool s_nvs_ready = false;

// Счётчик рабочих секунд до периодического сброса фактов в NVS (раз в 60 с)
static uint32_t s_nvs_flush_accum = 0;
static constexpr uint32_t NVS_FLUSH_INTERVAL_SEC = 60;

// Заводские значения планов (в часах, по эскизу Экрана 2) и привязка к контурам
static const float DEFAULT_PLAN_HOURS[MAINT_NODE_COUNT] = {
    100.0f, // MAINT_NODE_AWD
    100.0f, // MAINT_NODE_FEED_PUMP
      6.0f, // MAINT_NODE_FABRIC
     10.0f, // MAINT_NODE_COLUMN
      4.0f, // MAINT_NODE_AQUAPHOR
     10.0f  // MAINT_NODE_ABRASIVE
};

static const MaintRunSource DEFAULT_RUN_SRC[MAINT_NODE_COUNT] = {
    RUN_SRC_HPD, // АВД -> датчик ВД / частотник
    RUN_SRC_LPD, // Насос подачи -> датчик НД
    RUN_SRC_LPD, // Ткань -> контур подачи (поменяй на RUN_SRC_HPD, если нужно от АВД)
    RUN_SRC_LPD, // Колонна -> контур подачи
    RUN_SRC_LPD, // Аквафор -> контур подачи
    RUN_SRC_HPD  // Абразив -> работа АВД
};

static MaintNodeState s_nodes[MAINT_NODE_COUNT];
static float s_return_bar_limit = 1.5f;

// Короткие NVS-ключи (до 15 символов по спецификации ESP-IDF)
static void make_key(char * out, size_t len, MaintNodeId id, char suffix) {
    snprintf(out, len, "n%u_%c", (unsigned)id, suffix);
}

static uint32_t hours_to_sec(float hours) {
    if (hours <= 0.0f) return 0;
    if (hours > 9999.0f) hours = 9999.0f;
    return (uint32_t)lroundf(hours * 3600.0f);
}

bool maint_init(void) {
    s_nvs_ready = s_prefs.begin("aquablast", false);

    for (uint8_t i = 0; i < MAINT_NODE_COUNT; i++) {
        MaintNodeId id = (MaintNodeId)i;
        uint32_t def_plan = hours_to_sec(DEFAULT_PLAN_HOURS[i]);

        s_nodes[i].run_src    = DEFAULT_RUN_SRC[i];
        s_nodes[i].dirty_fact = false;

        if (s_nvs_ready) {
            char k_fact[8], k_plan[8], k_cnt[8];
            make_key(k_fact, sizeof(k_fact), id, 'f');
            make_key(k_plan, sizeof(k_plan), id, 'p');
            make_key(k_cnt,  sizeof(k_cnt),  id, 'c');

            s_nodes[i].fact_sec    = s_prefs.getUInt(k_fact, 0);
            s_nodes[i].plan_sec    = s_prefs.getUInt(k_plan, def_plan);
            s_nodes[i].reset_count = s_prefs.getUInt(k_cnt,  0);
        } else {
            s_nodes[i].fact_sec    = 0;
            s_nodes[i].plan_sec    = def_plan;
            s_nodes[i].reset_count = 0;
        }
    }

    if (s_nvs_ready) {
        uint32_t bar_x10 = s_prefs.getUInt("ret_bar10", 15);
        s_return_bar_limit = (float)bar_x10 / 10.0f;
    }

    s_nvs_flush_accum = 0;
    return s_nvs_ready;
}

void maint_tick_1s(bool hpd_running, bool lpd_running) {
    bool any_ticked = false;

    for (uint8_t i = 0; i < MAINT_NODE_COUNT; i++) {
        bool active = false;
        switch (s_nodes[i].run_src) {
            case RUN_SRC_HPD: active = hpd_running; break;
            case RUN_SRC_LPD: active = lpd_running; break;
            case RUN_SRC_ANY: active = (hpd_running || lpd_running); break;
        }

        if (active) {
            s_nodes[i].fact_sec++;
            s_nodes[i].dirty_fact = true;
            any_ticked = true;
        }
    }

    if (!any_ticked || !s_nvs_ready) return;

    // Пишем в NVS раз в 60 рабочих секунд и только те узлы, которые реально тикали
    s_nvs_flush_accum++;
    if (s_nvs_flush_accum >= NVS_FLUSH_INTERVAL_SEC) {
        s_nvs_flush_accum = 0;
        for (uint8_t i = 0; i < MAINT_NODE_COUNT; i++) {
            if (s_nodes[i].dirty_fact) {
                char k_fact[8];
                make_key(k_fact, sizeof(k_fact), (MaintNodeId)i, 'f');
                s_prefs.putUInt(k_fact, s_nodes[i].fact_sec);
                s_nodes[i].dirty_fact = false;
            }
        }
    }
}

void maint_set_plan_hours(MaintNodeId id, float hours) {
    if (id >= MAINT_NODE_COUNT) return;

    uint32_t new_plan = hours_to_sec(hours);
    s_nodes[id].plan_sec = new_plan;

    if (s_nvs_ready) {
        char k_plan[8];
        make_key(k_plan, sizeof(k_plan), id, 'p');
        s_prefs.putUInt(k_plan, new_plan);
    }
}

uint32_t maint_reset_node(MaintNodeId id) {
    if (id >= MAINT_NODE_COUNT) return 0;

    uint32_t prev_fact = s_nodes[id].fact_sec;
    s_nodes[id].fact_sec = 0;
    s_nodes[id].reset_count++;
    s_nodes[id].dirty_fact = false;

    if (s_nvs_ready) {
        char k_fact[8], k_cnt[8];
        make_key(k_fact, sizeof(k_fact), id, 'f');
        make_key(k_cnt,  sizeof(k_cnt),  id, 'c');
        s_prefs.putUInt(k_fact, 0);
        s_prefs.putUInt(k_cnt,  s_nodes[id].reset_count);
    }

    return prev_fact;
}

const MaintNodeState * maint_get_node(MaintNodeId id) {
    if (id >= MAINT_NODE_COUNT) return NULL;
    return &s_nodes[id];
}

uint32_t maint_get_remaining_sec(MaintNodeId id) {
    if (id >= MAINT_NODE_COUNT) return 0;
    if (s_nodes[id].fact_sec >= s_nodes[id].plan_sec) return 0;
    return s_nodes[id].plan_sec - s_nodes[id].fact_sec;
}

uint32_t maint_get_nearest_service_sec(MaintNodeId * out_nearest_node) {
    uint32_t min_rem = UINT32_MAX;
    MaintNodeId best = MAINT_NODE_AWD;

    for (uint8_t i = 0; i < MAINT_NODE_COUNT; i++) {
        // Игнорируем узлы с нулевым планом (если какой-то узел отключён)
        if (s_nodes[i].plan_sec == 0) continue;

        uint32_t rem = maint_get_remaining_sec((MaintNodeId)i);
        if (rem < min_rem) {
            min_rem = rem;
            best = (MaintNodeId)i;
        }
    }

    if (min_rem == UINT32_MAX) min_rem = 0;
    if (out_nearest_node != NULL) *out_nearest_node = best;
    return min_rem;
}

bool maint_is_any_service_due(void) {
    return maint_get_nearest_service_sec(NULL) == 0;
}

float maint_get_return_bar_limit(void) {
    return s_return_bar_limit;
}

void maint_set_return_bar_limit(float bar) {
    if (bar < 0.1f) bar = 0.1f;
    if (bar > 10.0f) bar = 10.0f;
    s_return_bar_limit = bar;

    if (s_nvs_ready) {
        s_prefs.putUInt("ret_bar10", (uint32_t)lroundf(bar * 10.0f));
    }
}

bool maint_is_column_low_pressure(bool lpd_running, float current_return_bar) {
    // Предупреждение по падению обратки имеет смысл только когда контур подачи работает
    if (!lpd_running) return false;
    return current_return_bar < s_return_bar_limit;
}

void maint_format_hours(uint32_t sec, bool round_up, char * buf, size_t buf_size) {
    if (buf == NULL || buf_size == 0) return;

    // 0.1 часа = 360 секунд (целочисленная арифметика без погрешностей float)
    uint32_t tenths = round_up ? ((sec + 359U) / 360U) : (sec / 360U);
    uint32_t whole  = tenths / 10U;
    uint32_t frac   = tenths % 10U;

    snprintf(buf, buf_size, "%lu.%lu", (unsigned long)whole, (unsigned long)frac);
}