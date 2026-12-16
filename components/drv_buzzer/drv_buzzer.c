#include <stdbool.h>
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_log.h"

#include "drv_buzzer.h"

static const char *TAG = "drv_buzzer";

#define BUZZER_LEDC_MODE    LEDC_LOW_SPEED_MODE //  0 - других альтернатив в esp32s3 нет
#define BUZZER_LEDC_TIMER   LEDC_TIMER_0 // какой таймер используем (нулевой в данном случае). их всего 4 аппаратных
#define BUZZER_LEDC_CHANNEL LEDC_CHANNEL_0 // какой канал используем (нулевой в данном случае). их всего 4 аппаратных. завязывается на pin

/* Значение enum LEDC_TIMER_x_BIT == числу бит, поэтому сдвиг работает напрямую. */
#define BUZZER_RES LEDC_TIMER_10_BIT
#define BUZZER_DUTY_MAX ((1u << BUZZER_RES) - 1u)   /* 1023 */
// 1) 1u << 10 = 0100 0000 0000
// 2) 0100 0000 0000 - 1u = 0011 1111 1111



#define BUZZER_DUTY_50 (1u << (BUZZER_RES - 1))    /* 512  */
// 1) BUZZER_RES - 1 = 9
// 2) 0000 0000 0001 << 9 = 0010 0000 0000 = 0x200


static struct
{
  bool ready;
  int gpio_num;
  bool active_low;
  uint32_t freq_hz; /* 0 — тишина */
} s_buzzer;


esp_err_t drv_buzzer_init(const drv_buzzer_cfg_t *cfg)
{
  if (cfg == NULL) {
    // if no config === return
    return ESP_ERR_INVALID_ARG;
  }
  if (s_buzzer.ready) {
    // if already ready == return
    ESP_LOGW(TAG, "already initialized");
    return ESP_ERR_INVALID_STATE;
  }

  /* 1. Таймер: частота и разрешение скважности. */
  // задаёт ритм (частоту)
  ledc_timer_config_t timer = {
    .speed_mode      = BUZZER_LEDC_MODE, // 0
    .duty_resolution = BUZZER_RES,  // 10 (на сколько мелких «шагов» таймер делит один цикл звуковой волны (от 0 до 1023). Чем больше бит, тем точнее можно настроить громкость/скважность.)
    .timer_num       = BUZZER_LEDC_TIMER, // какой таймер
    .freq_hz         = DRV_BUZZER_FREQ_TEST, //частота звука в Герцах (сколько полных циклов волны пройдёт за секунду: например, 2000 Гц — низкий писк, 4500 Гц — высокий). сейчас выставлено 2500
    .clk_cfg         = LEDC_AUTO_CLK,
  };

  esp_err_t err = ledc_timer_config(&timer);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "timer config failed: %s", esp_err_to_name(err));
    return err;
  }

  /* 2. Канал: пин, привязка к таймеру, полярность. */
  // управляет конкретной ножкой (GPIO)
  ledc_channel_config_t ch = {
    .gpio_num   = cfg->gpio_num,
    .speed_mode = BUZZER_LEDC_MODE, // 0
    .channel    = BUZZER_LEDC_CHANNEL, // 0
    .intr_type  = LEDC_INTR_DISABLE, // отключает прерывания (нам не нужно, чтобы процессор отвлекался на каждый переход волны).
    .timer_sel  = BUZZER_LEDC_TIMER, // 0
    .duty       = 0, /* сразу тишина */
    .hpoint     = 0,
    .flags.output_invert = cfg->active_low ? 1 : 0,
  };
  err = ledc_channel_config(&ch);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "channel config failed: %s", esp_err_to_name(err));
    return err;
  }

  s_buzzer.ready      = true;
  s_buzzer.gpio_num   = cfg->gpio_num;
  s_buzzer.active_low = cfg->active_low;
  s_buzzer.freq_hz    = 0;

  ESP_LOGI(TAG, "ready: gpio=%d, active_%s, %u Hz timer, %u bits",
           cfg->gpio_num,
           cfg->active_low ? "low" : "high",
           (unsigned)DRV_BUZZER_FREQ_TEST,
           (unsigned)BUZZER_RES);
  return ESP_OK;
}



esp_err_t drv_buzzer_tone(uint32_t freq_hz)
{
  if (!s_buzzer.ready) {
    return ESP_ERR_INVALID_STATE;
  }
  if (freq_hz == 0) {
    return drv_buzzer_silence();
  }

  /* 1. Сначала частота: пока duty = 0, смена частоты ни на что не влияет. */
  esp_err_t err = ledc_set_freq(BUZZER_LEDC_MODE, BUZZER_LEDC_TIMER, freq_hz);
  if (err != ESP_OK) {
    /* Не влезло в 10 бит или частота вне диапазона таймера. */
    ESP_LOGE(TAG, "freq %u Hz rejected: %s", (unsigned)freq_hz, esp_err_to_name(err));
    return err;
  }

  /* 2. Теперь скважность 50% и защёлкнуть её в железе. */
  err = ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, BUZZER_DUTY_50);
  if (err != ESP_OK) {
    return err;
  }

  // применить текущий duty
  err = ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL);
  if (err != ESP_OK) {
    return err;
  }

  s_buzzer.freq_hz = freq_hz;
  return ESP_OK;
}

esp_err_t drv_buzzer_silence(void)
{
  if (!s_buzzer.ready) {
    return ESP_ERR_INVALID_STATE;
  }

  esp_err_t err = ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, 0);
  if (err != ESP_OK) {
    return err;
  }
  err = ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL);
  if (err != ESP_OK) {
    return err;
  }

  s_buzzer.freq_hz = 0;
  return ESP_OK;
}

uint32_t drv_buzzer_freq_hz(void)
{
  return s_buzzer.ready ? s_buzzer.freq_hz : 0;
}

esp_err_t drv_buzzer_deinit(void)
{
  if (!s_buzzer.ready) {
    return ESP_ERR_INVALID_STATE;
  }

  /* Сначала гарантированная тишина, потом останавливаем канал на том же уровне. */
  esp_err_t err = drv_buzzer_silence();
  if (err != ESP_OK) {
    return err;
  }

  err = ledc_stop(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL,
                  s_buzzer.active_low ? 1 : 0);
  if (err != ESP_OK) {
    return err;
  }

  s_buzzer.ready = false;
  return ESP_OK;
}