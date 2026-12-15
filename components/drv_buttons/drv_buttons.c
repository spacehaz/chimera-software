#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_log.h"

#include "drv_buttons.h"

static const char *TAG = "drv_buttons";

/* 1 = отпущена (pull-up), 0 = нажата */
static bool s_stable[BTN_COUNT];     /* подтверждённое состояние */
static bool s_reported[BTN_COUNT];   /* что уже отдали наружу */
static uint8_t s_history[BTN_COUNT];    /* 3 младших бита — последние чтения */


static const gpio_num_t s_pins[BTN_COUNT] = {
  [BTN_OK] = GPIO_NUM_4,
  [BTN_CANCEL] = GPIO_NUM_5,
  [BTN_UP] = GPIO_NUM_6,
  [BTN_DOWN] = GPIO_NUM_7,
};


void drv_buttons_init(void)
{
    gpio_config_t cfg = {
      .pin_bit_mask = 0,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
    };

    for (int i = 0; i < BTN_COUNT; i++) {
      // 0, 1, 2, 3
      // 
      cfg.pin_bit_mask |= (1ULL << s_pins[i]);
      
      // НЕ НАЖАТО, эквивалентно 1
      s_stable[i]   = true;    /* в покое линия подтянута вверх */


      // сообщено наружу
      s_reported[i] = true;    /* наружу уже «отпущена» — событий не будет */
      s_history[i]  = 0x07;    /* три единицы = три чтения «отпущена» */
    }

    ESP_ERROR_CHECK(gpio_config(&cfg));
    ESP_LOGI(TAG, "buttons: %d pins configured", BTN_COUNT);
}


int drv_buttons_poll(btn_event_t *out, int max)
{
    int n = 0;

    for (int i = 0; i < BTN_COUNT; i++) {
        uint8_t raw = (uint8_t)gpio_get_level(s_pins[i]); // 1 (static) or 0 (pushed)

        s_history[i] = (uint8_t)(((s_history[i] << 1) | raw) & 0x07); // новый raw замер + обрезание самого старого замера

        if (s_history[i] == 0x00) {
            s_stable[i] = false;      /* три «0» подряд — нажата */
        } else if (s_history[i] == 0x07) {
            s_stable[i] = true;       /* три «1» подряд — отпущена */
        }

        if (s_stable[i] != s_reported[i] && n < max) {
            out[n].id     = (btn_id_t)i;
            out[n].evt    = s_stable[i] ? BTN_EVT_RELEASE : BTN_EVT_PRESS;
            s_reported[i] = s_stable[i];
            n++;
        }
    }

    return n;
}