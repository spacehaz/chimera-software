/* Спрайты анимации питомца.
   Кадры хранятся в sprites.c как static — наружу отдаётся только таблица
   указателей, чтобы main.c не зависел от их количества и размера. */

#pragma once

#include <stdint.h>

/* Размер кадра в пикселях (XBM, 1 бит на пиксель). */
#define SRC_W 32
#define SRC_H 32

/* Сколько кадров в анимации. Задаётся вручную: sizeof по extern-массиву
   в другом модуле недоступен. */
#define MONSTERA_FRAME_COUNT 6

/* Каждый кадр — SRC_W/8 * SRC_H байт, по строкам, LSB = левый пиксель. */
extern const uint8_t *const monstera_frames[MONSTERA_FRAME_COUNT];
