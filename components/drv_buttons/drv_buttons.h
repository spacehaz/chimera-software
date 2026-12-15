#ifndef DRV_BUTTONS_H
#define DRV_BUTTONS_H
#define BTN_COUNT 4
#include <stdint.h>



typedef enum
{
  BTN_OK = 0,
  BTN_CANCEL,
  BTN_UP,
  BTN_DOWN
} btn_id_t;

typedef enum
{
  BTN_EVT_PRESS,
  BTN_EVT_RELEASE
} btn_evt_t;

typedef struct
{
  btn_id_t  id;
  btn_evt_t evt;
} btn_event_t;

void drv_buttons_init(void);

/* Вызывать раз в 10 мс. Пишет до max событий, возвращает сколько записал. */
int drv_buttons_poll(btn_event_t *out, int max);

#endif // DRV_BUTTONS_H