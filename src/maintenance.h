#ifndef MAINTENANCE_H
#define MAINTENANCE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// 6 контролируемых узлов Экрана 2 (порядок строго по эскизу сверху вниз)
typedef enum {
    MAINT_NODE_AWD = 0,       // 1. АВД (уплотнения / масло)
    MAINT_NODE_FEED_PUMP,     // 2. Насос подачи (уплотнения)
    MAINT_NODE_FABRIC,        // 3. Ткань (переливной фильтр)
    MAINT_NODE_COLUMN,        // 4. Колонна (песчаная, плановая промывка + обратка 1.5 бар)
    MAINT_NODE_AQUAPHOR,      // 5. Аквафор 5 мкм (картридж)
    MAINT_NODE_ABRASIVE,      // 6. Абразив (цикл замены)
    MAINT_NODE_COUNT
} MaintNodeId;

// От какого контура наматываются моточасы конкретного узла
typedef enum {
    RUN_SRC_HPD = 0,          // Активен контур высокого давления (АВД)
    RUN_SRC_LPD,              // Активен контур низкого давления (насос подачи)
    RUN_SRC_ANY               // Работает любой из контуров
} MaintRunSource;

typedef struct {
    uint32_t fact_sec;        // Наработка после последнего сброса (секунды)
    uint32_t plan_sec;        // Предельное/плановое время ТО (секунды)
    uint32_t reset_count;     // Количество выполненных замен (обнулений)
    MaintRunSource run_src;   // Источник сигнала работы
    bool dirty_fact;          // Флаг: наработка менялась и ждёт плановой записи в NVS
} MaintNodeState;

// Инициализация NVS и загрузка всех 6 узлов + уставок
bool maint_init(void);

// Вызывать ровно 1 раз в секунду из главного цикла
// hpd_running — работает ли АВД (датчик ВД > порога / частотник в работе)
// lpd_running — работает ли насос подачи (датчик НД > порога)
void maint_tick_1s(bool hpd_running, bool lpd_running);

// Установить плановое значение в часах (например, 4.5 ч) — сразу сохраняется в NVS
void maint_set_plan_hours(MaintNodeId id, float hours);

// Сброс факта (замена расходника): fact = 0, reset_count++, мгновенная запись в NVS
// Возвращает наработку в секундах до сброса (для записи в будущий CSV-лог)
uint32_t maint_reset_node(MaintNodeId id);

// Получить состояние конкретного узла (только чтение)
const MaintNodeState * maint_get_node(MaintNodeId id);

// Остаток времени до ТО конкретного узла в секундах (0, если пора обслуживать)
uint32_t maint_get_remaining_sec(MaintNodeId id);

// Минимальный остаток среди всех 6 узлов (для панели "Время до обслуживания")
// В *out_nearest_node (если != NULL) записывается ID самого ближайшего узла
uint32_t maint_get_nearest_service_sec(MaintNodeId * out_nearest_node);

// Проверка, просрочен ли хотя бы один из 6 узлов
bool maint_is_any_service_due(void);

// Порог давления обратки для колонны (по умолчанию 1.5 бар)
float maint_get_return_bar_limit(void);
void  maint_set_return_bar_limit(float bar);
bool  maint_is_column_low_pressure(bool lpd_running, float current_return_bar);

// Форматирование секунд в строку десятых долей часа (например, "1.9", "100.0")
// round_up = false для Факта (1ч 54м = "1.9"), true для Остатка ("0.0" только при 0 сек)
void maint_format_hours(uint32_t sec, bool round_up, char * buf, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif // MAINTENANCE_H