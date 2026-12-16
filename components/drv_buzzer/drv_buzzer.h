#ifndef DRV_BUZZER_H
#define DRV_BUZZER_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* Пассивный модуль на 9012: нужен меандр, постоянка молчит. */
#define DRV_BUZZER_GPIO        15
#define DRV_BUZZER_ACTIVE_LOW  true   /* звук при низком уровне; проверить на стенде */
#define DRV_BUZZER_FREQ_TEST   2500   /* середина паспортного диапазона 2–5 кГц */

typedef struct
{
  int  gpio_num;
  bool active_low;
} drv_buzzer_cfg_t;

/* Настроить LEDC. duty = 0, то есть сразу тишина. */
esp_err_t drv_buzzer_init(const drv_buzzer_cfg_t *cfg);

/* Включить меандр 50% на заданной частоте. */
esp_err_t drv_buzzer_tone(uint32_t freq_hz);

/* Тишина: duty = 0 с учётом полярности (для active_low это постоянный высокий). */
esp_err_t drv_buzzer_silence(void);

/* Текущая частота; 0 — тишина. */
uint32_t drv_buzzer_freq_hz(void);

/* Остановить таймер и освободить канал. */
esp_err_t drv_buzzer_deinit(void);

#endif // DRV_BUZZER_H