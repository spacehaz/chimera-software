#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#define BLE_CARD_VERSION        1u
#define BLE_CARD_FLAG_FLOWERING 0x01u

/* Рабочая структура в приложении. На провод уходит не она — см. ble_set_card(). */
typedef struct {
    uint32_t name_seed;
    uint16_t generation;
    uint8_t  stage;
    uint8_t  flags;      /* bit0: цветёт */
    int16_t  water;      /* 0..1000 */
    int16_t  energy;
    int16_t  health;
} ble_card_t;



void ble_start(void);
void ble_set_card(const ble_card_t *card);
void ble_notify_state(void);

#ifdef __cplusplus
}
#endif

