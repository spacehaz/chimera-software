#ifndef GAME_LOGIC_H
#define GAME_LOGIC_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>


#define NAME_LEN 6

void gl_name_generate(uint32_t *rng_state, char out[NAME_LEN + 1]);

typedef struct {
  uint8_t a; // parent a
  uint8_t b; // parent b
} gene_t;
// 16 bits / 2 bytes


typedef struct
{
  gene_t growth; /* speed of growth */
  gene_t water; /* how much water needs */
  gene_t temp; /* preferred temperature */
  gene_t soil; /* preferred of soil change */
  gene_t fertility; /* seeds */
  gene_t hardiness; /* stress resistance */
  gene_t look; /* how does it look */
} genotype_t;

// 14 bytes



typedef enum
{
  STAGE_DORMANT,
  STAGE_SPROUT,
  STAGE_GROWING,
  STAGE_MATURE,
  STAGE_FLOWERING,
  STAGE_FRUITING,
  STAGE_WITHERED,
  STAGE_DEAD
} stage_t;
// stages of growth (totally 4 bytes == 32 bits)





typedef struct
{
  /* identity */
  uint32_t id;
  char name[NAME_LEN + 1];
  genotype_t genes;
  uint16_t generation;

  /* age */
  uint64_t age_s;
  uint32_t stage_s;
  stage_t stage;

  int16_t water;
  int16_t energy;
  int16_t health;
  int16_t soil;
  int16_t stress;

  /* env, last check */
  int16_t env_temp_c10;
  int16_t env_humidity;
  int16_t env_light;
  int16_t env_air;

  /* interaction */
  uint32_t last_touch_age;
  uint32_t neglect_s;

  /* flowering */
  bool flowering;
  uint8_t pollen_left;
  uint8_t fruits;
} plant_t;

_Static_assert(sizeof(gene_t) == 2, "gene_t layout changed");
_Static_assert(sizeof(genotype_t) == 14, "genotype_t layout changed");
_Static_assert(offsetof(plant_t, genes) == 11, "unexpected padding before genes");
_Static_assert(offsetof(plant_t, age_s) == 32, "unexpected padding before age_s");
_Static_assert(offsetof(plant_t, last_touch_age) == 68, "unexpected padding before last_touch_age");
_Static_assert(sizeof(plant_t) == 80, "plant_t layout changed — bump storage version");


#endif // GAME_LOGIC_H
