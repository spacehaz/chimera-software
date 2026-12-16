# Chimera — ESP32-S3 project (ESP-IDF 6.1)

Pet "chimera" firmware for an ESP32-S3-DevKitC-1 N16R8 (16MB flash, 8MB Octal PSRAM).
Part of the embedded plan in `../CLAUDE.md`. The project was recreated from scratch, step by step.

## Learning mode (read first)

- The user writes the code. Claude explains, reviews and gives small examples on request.
- Do not hand over finished firmware for the current topic. Give specs, commands and review.
- Explain each step (what the command or line does) before moving on.
- Work one step at a time and wait for the user's output before the next step.
- Types, interfaces and data-model specs are fine to write out in full — the user implements them.

## Environment

- ESP-IDF: `~/.espressif/v6.1.1/esp-idf`
- Activate in every new terminal tab: `. ~/.espressif/v6.1.1/esp-idf/export.sh`
- Project path: `/Users/hazobaykulov/www/C/chimera-software`
- Predecessor path was `/Users/hazobaykulov/www/native-dev/C-CPP/chimera`. If a command in old notes
  points there, substitute the current path.
- The parent folder is `C-CPP` (no `&` in the path: unquoted `&` breaks the ESP-IDF build).
- The shell does not persist env vars: run `export.sh` again in each new session.

---

# Product vision

A physical pet plant ("chimera") on a handheld ESP32-S3 device. The device is the **entire
product** — the whole game loop runs on it, offline, with no server and no phone app.

## Scope decision (locked)

**No backend, no mobile app, no web app, no marketplace.** Device only, plus device-to-device
interaction over BLE.

What this removes: accounts, sync conflicts, payments, secure boot / eFuse anti-cheat, OTA,
privacy/GDPR surface, App Store rules, 30% IAP cut, servers that shut down.

What it keeps: care loop, needs, death, genetics, genotype/phenotype, flowering, pollination,
hybrids, lineage, pollen trading — all of it, entirely on-device.

Consequence: the only "network" is two devices meeting in person. That is the social layer and
it is deliberate — it makes a rare device a *feature*, not an empty map.

Monetization, if any: sell the hardware. Optional later path that needs no backend: physical
seed cards (NFC tag or a code entered by buttons).

If the user base ever justifies it, a server can be added on top later **without changing the
device data model** — the device stays the source of truth, the server becomes a mirror.

## v0.1 scope

One plant, four needs (water, energy, temperature, attention), no genetics. Prove the care loop
is pleasant first. Genetics is designed on paper and tested in `game_logic` before it ships.

Later: genetics, flowering/pollination, BLE meetings, lineage, seed library UI.

---

# Hardware

On hand / planned:

| Part | Role | Interface | Notes |
|---|---|---|---|
| ESP32-S3-DevKitC-1 N16R8 | MCU | — | GPIO26–37 busy (Octal PSRAM) — do not use |
| 1.3" OLED 128×64 | plant face, menus, QR | I²C | driver **SSD1106** (not SSD1306), often SH1106 clones; 2-column offset; addr `0x3C`/`0x3D`; monochrome blue |
| Passive buzzer module | sounds | GPIO + LEDC PWM | 9012 transistor driver; 2–5 kHz resonance; likely **inverted** logic (sounds on LOW) — verify on the bench |
| MPU6050 | touch / shake / walk detection | I²C, `0x68` | use INT pin on an RTC-capable GPIO for deep-sleep wake; ~4 mA active |
| BME680 | temp, humidity, pressure, air quality | I²C, `0x76`/`0x77` | needs warm-up hours; heater draws current; temp reads 1–3 °C high near MCU — offset or relocate |
| Buttons (2–3, planned) | water / feed / menu | GPIO + pull-up | debounce in software; 3 recommended |

Missing / to add later:
- **Capacitive soil moisture sensor** (analog, on ADC1 — never resistive, it corrodes). Without it,
  watering is just a timed button and the "care for a plant" premise weakens.
- **Light sensor** (BH1750, `0x23`) if the "take me to the window" mechanic is kept.
- Battery + charging. Compute the duty cycle before designing the enclosure.

I²C bus: display `0x3C`, MPU6050 `0x68`, BME680 `0x76` — no conflicts. Multiple modules in
parallel on the pull-ups is usually fine (~1.5 kΩ combined).

---

# Firmware architecture

Three layers. One rule matters most:

> **`game_logic` includes no ESP-IDF header.** It receives `dt` and actions, returns state and
> events. Everything else is hardware.

```
app        screens, FSM, scheduler, meeting mode   — knows hardware and game
drivers    oled, buzzer, imu, env, buttons, nvs, ble — knows hardware, not game
game_logic pure simulation + genetics + lineage     — knows nothing
```

Planned component layout:

```
components/
  game_logic/        pure simulation, test/ with Unity
  drv_oled/          u8g2 wrapper for SSD1106 (2-column offset)
  drv_buzzer/        LEDC, note playback
  drv_imu/           MPU6050: init, read, motion interrupt
  drv_env/           BME680 (Bosch BME68x driver, forced mode)
  drv_buttons/       GPIO pull-up, debounce, event queue
  drv_ble/           NimBLE: meeting mode, pollen exchange protocol
  store/             NVS: garden blob, versioning
main/
  main.c             app_main only: init + start
```

## Execution model: one event queue

| Event | Source | Rate |
|---|---|---|
| `TICK` | `esp_timer` | 1 s (simulation), 5 fps (animation) |
| `BUTTON(id, press/release)` | button ISR → queue | on press |
| `MOTION` | MPU6050 INT or poll | on shake |
| `ENV(temp, hum, press, gas)` | BME680 | every 5 min |
| `SOUND(kind)` | game | on event |

A single `app_task` drains the queue, calls `game_logic`, then renders. Drivers are called only
from that task — no mutexes needed, easy to debug.

## Boot / use-case flow

1. **Start (~0–2 s).** NVS init → I²C scan (`0x3C`, `0x68`, `0x76`). A missing sensor shows
   "sensor X not found" but the game keeps running. Short boot sound, logo 1–2 s.
2. **First run or not.** No pet in NVS → seed selection (3 fixed starters: hardy / fast / strange),
   buttons only. Pet exists → restore.
3. **Catch-up after downtime.** Load state → estimate elapsed time → `gl_step` with `dt` clamped
   (e.g. 12 h) → screen says "I missed you a little". Power loss must **never** kill the plant;
   a clock reset puts it to sleep, not to death.
4. **Life.** Tick moves the simulation. Save to NVS once a minute (not every tick — flash wear).
   Button → action → sound → redraw. Shake → stroke event. BME680 every 5 min. After 60 s idle
   the OLED sleeps; the plant keeps living.
5. **Sleep (battery).** After 10 min idle → deep sleep, wake on button or MPU6050 INT on an
   RTC-capable GPIO. RAM is lost, so step 3 runs on every wake — make restore idempotent so
   "sleep" and "power on" share one code path.
6. **Flowering.** When `game_logic` emits `EVT_FLOWERED`, switch screen, play a melody.

Naming: **the plant names itself.** Generate a name from syllables out of a seed number; the user
re-rolls with a button. No text input on a 3-button device.

## Screens (FSM)

```
BOOT → SPLASH → (no pet) SEED_SELECT → PET
              └ (pet) ────────────────→ PET ⇄ MENU (water/feed/info)
                                         │
                            60 s idle  ▼            button / shake
                                    SLEEP_SCREEN → PET
                           10 min idle  ▼
                               DEEP_SLEEP → BOOT (wake)
```

`ERROR` screen for a missing sensor or corrupt NVS, exit with a button.

---

# game_logic data model

Five principles:

1. **No pointers, no heap.** Fixed arrays inside one struct — writable to NVS as a blob.
2. **No `float`.** Determinism: host tests and ESP32 must agree bit-for-bit. Fractions in fixed
   point (0..1000).
3. **Time comes from outside.** No current time inside the struct, only accumulated age.
4. **Genotype separate from state.** Genes are constant for life; needs change. Never mix.
5. **Derived values are not stored.** Effective growth rate = f(genes, health, water). Compute it.

## Genetics

```c
typedef struct {
    int16_t value;       /* contribution to phenotype, 0..1000 */
    uint8_t dominance;   /* rank: higher suppresses lower */
    uint8_t flags;       /* recessive / lethal combo / mutation */
} allele_def_t;

typedef struct {
    uint8_t a;           /* from one parent */
    uint8_t b;           /* from the other */
} gene_t;

typedef struct {
    gene_t growth;       /* growth speed */
    gene_t water;        /* water demand */
    gene_t temp;         /* preferred temperature */
    gene_t soil;         /* soil-change demand */
    gene_t fertility;    /* seeds per pollination */
    gene_t hardiness;    /* stress tolerance */
    gene_t look;         /* phenotype: colour/form/size */
} genotype_t;            /* 14 bytes, no padding (all members uint8_t) */
```

**Alleles are indices, not values.** `allele_def_t` lives in a `static const` table in `.c`:

```c
#define ALLELES_PER_GENE 8
static const allele_def_t allele_table[GENE_COUNT][ALLELES_PER_GENE];
```

Why indices: rebalancing edits one table row and every saved seed — old and new — plays by the
new rules. Storing values would freeze the balance into saved data. **Do not** build a
`[256][256]` dominance table; dominance is a rank, resolved by one rule:

```c
/* equal ranks → incomplete dominance (average) */
```

## Seed

```c
typedef struct {
    uint32_t   id;            /* unique, from next_id */
    uint32_t   name_seed;     /* name generated deterministically from it */
    genotype_t genes;
    uint16_t   generation;    /* 0 = starter seed */
    uint8_t    mutations;
    uint8_t    viability;     /* 0..100 germination chance */
    uint32_t   parent_a;      /* seed ids, not names */
    uint32_t   parent_b;
} seed_t;                     /* 36 bytes (2 bytes padding) */
```

Name as a number (`name_seed`) avoids UTF-8, saves space, and re-rolling is `name_seed++`.

## Plant

```c
typedef enum {
    STAGE_DORMANT, STAGE_SPROUT, STAGE_GROWING, STAGE_MATURE,
    STAGE_FLOWERING, STAGE_FRUITING, STAGE_WITHERED, STAGE_DEAD
} stage_t;

typedef struct {
    /* identity — never changes */
    uint32_t    id;
    uint32_t    name_seed;
    genotype_t  genes;
    uint16_t    generation;

    /* age */
    uint64_t    age_s;        /* monotonic, never decrease */
    uint32_t    stage_s;      /* seconds in current stage */
    stage_t     stage;

    /* vitals, 0..1000 */
    int16_t     water;
    int16_t     energy;
    int16_t     health;
    int16_t     soil;
    int16_t     stress;       /* accumulated; slow to rise, slower to fall */

    /* environment, last sample */
    int16_t     env_temp_c10; /* 215 = 21.5 °C */
    int16_t     env_humidity;
    int16_t     env_light;
    int16_t     env_air;

    /* interaction */
    uint32_t    last_touch_age;
    uint32_t    neglect_s;

    /* flowering */
    bool        flowering;
    uint8_t     pollen_left;
    uint8_t     fruits;
} plant_t;
```

Notes:
- `stage_s` is separate from `age_s` — transitions depend on time **in stage**, not total age.
- `stress` is accumulated, not instantaneous. It is what produces withering instead of instant
  death, and it is the main source of the "alive" feeling.

## Root (what goes to NVS)

```c
#define MAX_SEEDS 64

typedef struct {
    uint32_t version;         /* always the first field */
    uint32_t checksum;

    plant_t  plant;
    seed_t   library[MAX_SEEDS];
    uint16_t library_count;

    uint32_t next_id;
    uint32_t rng_state;       /* part of determinism — must be persisted */
} garden_t;
```

- `rng_state` in the saved state is **mandatory**. Reseeding the RNG on boot breaks
  reproducibility and makes tests meaningless.
- Validate `library_count <= MAX_SEEDS` on read, or you read past the array.

## Not in the struct

| Do not store | Why |
|---|---|
| `float` | cross-platform determinism |
| pointers / variable-length strings | cannot serialize as one blob |
| current time, `struct tm` | arrives as `dt` |
| derived values (effective growth, "mood") | recompute |
| full phenotype (colour, form) | computed from `genes` at draw time |
| screen / menu state | belongs to `app`, not `game_logic` |

## Interface

```c
void gl_garden_init(garden_t *g, uint32_t rng_seed);
void gl_step(garden_t *g, int64_t dt_s, const env_sample_t *env, gl_events_t *out);
void gl_action(garden_t *g, action_t act, const void *arg, gl_events_t *out);
```

`gl_step` must **subdivide a large `dt` internally** into steps of ~60 s. Otherwise a day of
downtime drops water to zero in one step and the plant dies despite being watered. This is the
classic simulation trap; the subdivision goes inside `game_logic`, never at the call site.

`gl_events_t` is a bitmask (`EVT_FLOWERED`, `EVT_READY_HARVEST`, `EVT_WITHERED`, `EVT_DIED`,
`EVT_BORED`). `game_logic` never acts — it only reports. `app` turns events into sound and
animation.

## Open decisions

1. **Lineage depth** — one generation (`parent_a/b`, cheap) vs. a full archive with eviction.
   Start with one generation.
2. **Withering stages** — single `health` scale, or `health` + an explicit withered counter for
   a clear "save it now" window.
3. **One plant or several** — a 3–4 slot garden changes the struct, the mechanics and the UI.
   Decide now, not later.

---

# C memory layout and storage format

## Alignment rules

| Type | Size | Alignment |
|---|---|---|
| `uint8_t` / `char` | 1 | 1 |
| `uint16_t` | 2 | 2 |
| `uint32_t` / `float` / pointer | 4 | 4 |
| `uint64_t` / `double` | 8 | 8 |
| struct | sum + padding | max alignment of members |

Computed `seed_t` layout:

```
id          0–3     (4)
name_seed   4–7     (4)
genes       8–21    (14)
generation  22–23   (2)
mutations   24      (1)
viability   25      (1)
           26–27 padding (align 4 for uint32_t)
parent_a    28–31   (4)
parent_b    32–35   (4)
= 36 bytes
```

Reordering fields does not help here (still 36). Do not chase bytes — 64 seeds × 36 B = 2.3 KB
against 512 KB SRAM.

## Why padding matters (and it is not about RAM)

Padding bytes are **uninitialized** and may hold stack garbage. Writing a raw struct blob to NVS
then causes:

- checksums and "did it change" comparisons to lie;
- unrelated memory contents written to flash.

And `sizeof` + field order become a **contract with the data on flash**. Change the struct and old
blobs read as garbage — the player loses a seed library collected over months.

## Rules

1. **Serialize field by field** by default:
   ```c
   nvs_set_u32(h, "id", g->plant.id);
   nvs_set_blob(h, "genes", &g->plant.genes, sizeof(genotype_t)); /* 14, padding-free — safe */
   ```
2. `__attribute__((packed))` only for a **serialized snapshot**, never for the working struct.
   Packed access on Xtensa can be slow or trap (`LoadStoreAlignmentCause`).
3. **`version` first field**, always, with a migration path on read
   (v1 blob → load → remap → save as v2).
4. Guard the contract in code:
   ```c
   _Static_assert(sizeof(seed_t) == 36, "seed_t layout changed — bump storage version");
   _Static_assert(offsetof(seed_t, parent_a) == 28, "unexpected padding");
   ```
   `-Wpadded` also reports every inserted padding byte.

---

# Buzzer (passive module, 9012 driver)

| Parameter | Value | Why |
|---|---|---|
| Mode | LEDC (hardware PWM) | non-blocking, precise frequency |
| Duty | ~50% | square wave, max loudness |
| Test frequency | 2500 Hz | middle of the 2–5 kHz resonance |
| Resolution | 10–13 bit | enough for 2–5 kHz |
| Silence | duty = 0 | mute without toggling the pin |
| Pin | any free, not 26–37 | busy on N16R8 |

Interface to implement: `buzzer_init(pin)`, `buzzer_tone(freq_hz, duration_ms)`,
`buzzer_silence()`, `buzzer_play(melody)` where melody is `(freq, duration)` pairs.

- Duration must be driven from the event queue, not `vTaskDelay` in the main task — otherwise
  buttons lag.
- Volume is **not** set by duty cycle (low duty sounds quiet *and* distorted). Vary duration and
  spacing instead.
- Verify polarity on the bench: apply HIGH, then LOW, note when it sounds. PNP (9012) is often
  inverted (sounds on LOW) — handle it with one flag in the driver.
- Sweep 2000/2500/3000/4000 Hz on your unit to find the real resonance peak.

---

# Device-to-device interaction (the only network)

**Meeting mode**, entered from the menu on both devices. ESP32-S3 can be central and peripheral
simultaneously — both sides advertise and scan, no "you connect, I wait".

Exchange:

1. **Identity** — a public key generated at first boot. Identity is the hardware; no account.
2. **Plant card** — name, phenotype (what is visible), flowering status. **No genotype**: hidden
   recessives stay hidden.
3. **Pollen** — the flower's genotype. This is where selection lives: you see the plant, not its
   insides.

Offspring are computed by **one** side (the pollen donor), not both — otherwise non-deterministic
RNG produces different results. The donor computes N seeds from (own genotype × received
genotype), signs them with its key, sends them back. The receiver verifies and stores. Every seed
then carries **provenance**, and lineage builds itself.

Both sides get seeds and a lineage entry — a meeting is an event, not a transaction.

NimBLE, one GATT service with three characteristics, 100–200 byte packets. No pairing, no phone,
no WiFi.

---

# Milestones

| Stage | Time | Shippable? |
|---|---|---|
| `game_logic` + host tests (care loop, genetics) | 2–4 weeks | tests green |
| Drivers: OLED, buzzer, buttons, IMU, BME680 | 3–4 weeks | — |
| Bench build, playable prototype | **~2 months** | yes, show friends |
| BLE meetings, pollen exchange | +3–4 weeks | yes |
| Enclosure, battery, sleep, polish | +2–3 months | yes |
| **Done as a hobby product** | **~5–6 months** | |

Order of work: **game → product → service → economy.** Each layer only matters if the previous
one works.

---

# Current state

Done:
1. `idf.py create-project chimera` (template created `main/chimera.c`, renamed to `main/main.c`)
2. `idf.py set-target esp32s3` (`CONFIG_IDF_TARGET="esp32s3"`)
3. `idf.py menuconfig`: flash 16MB, Octal PSRAM enabled (`CONFIG_SPIRAM_MODE_OCT=y`)
4. `main/CMakeLists.txt` uses `main.c`
5. Component `components/game_logic/`: `CMakeLists.txt`, `game_logic.h`, `game_logic.c`, `test/`
6. `main/CMakeLists.txt` has `REQUIRES game_logic`
7. `main/main.c`: pet loop (hunger 50, `feed_pet` when < 70, 5 s delay). Main project builds.
   Заменено настоящей моделью (см. 11): `feed_pet` и `chimera_pet_t` удалены.
8. `test_app/`: Unity project for `game_logic`, builds for esp32s3.
   `test_app/CMakeLists.txt` (`EXTRA_COMPONENT_DIRS`, `TEST_COMPONENTS "game_logic"`, no
   `MINIMAL_BUILD`), `test_app/sdkconfig.defaults`, `test_app/main/{CMakeLists.txt,main.c}`,
   `components/game_logic/test/{CMakeLists.txt,test_game_logic.c}`.
9. `.gitignore`: `build/`, `sdkconfig.old`, `managed_components/`, `dependencies.lock`
10. `git init` done, one commit (`added initial version`)
11. `components/game_logic/`: `NAME_LEN` + `gl_name_generate` (таблица из 16 слогов по 2 буквы,
    `rng_next` xorshift32, всегда 6 символов). Добавлены `gene_t`, `genotype_t`, `stage_t`,
    `plant_t` (с `char name[NAME_LEN+1]`, 80 байт) и `_Static_assert` на `sizeof`/`offsetof`.
12. `components/game_logic/test/`: два Unity-теста (форма имени, детерминизм). `test_app` гоняет
    их на устройстве через `unity_run_all_tests()` — интерактивное меню убрано.
13. `components/drv_buttons/`: `drv_buttons_init` + `drv_buttons_poll` (опрос 10 мс, история 3 бита
    = 30 мс дебаунса, события только на переходах). Проверено на железе: GPIO4/5/6 на GND,
    внутренний pull-up.
14. `test_app/CMakeLists.txt`: `set(COMPONENTS "main" "game_logic")` — без этого в тестовую сборку
    попадал `drv_ble` и падал на `nimble/nimble_port.h`.

Next (in order):

1. `gl_garden_init` + `gl_step`: пока только `age_s += dt` и медленный расход воды. `gl_step`
   обязан сам дробить большой `dt` на шаги ~60 с (никогда на стороне вызывающего). Тест на это.
2. `garden_t`, `seed_t`, `allele_def_t` + таблица аллелей (`static const`, индексы, не значения).
3. **`store` — ОТЛОЖЕНО, спека согласована, реализовать позже:**
   - `components/store/`, `REQUIRES nvs_flash game_logic`.
   - API: `store_init`, `store_load`, `store_save`, `store_erase`;
     `store_result_t { STORE_OK, STORE_EMPTY, STORE_CORRUPT }`.
   - `store_init` обязан повторять `nvs_flash_init()` на `ESP_ERR_NVS_NO_FREE_PAGES` и
     `ESP_ERR_NVS_NEW_VERSION_FOUND` (erase + init), иначе все последующие `nvs_set_*` молча падают.
   - namespace `"chimera"`, поле за полем. Блоб всей структуры нельзя: у `plant_t` паддинг на
     байтах 25, 28–31, 66–67, 79 и он уйдёт на flash мусором.
     Ключи: `ver` u32; `id` u32; `name` blob 7; `genes` blob 14; `gen` u16; `age` u64;
     `stage_s` u32; `stage` u8; `water`/`energy`/`health`/`soil`/`stress` i16;
     `env_t`/`env_h`/`env_l`/`env_a` i16; `touch` u32; `neglect` u32;
     `flower`/`pollen`/`fruits` u8.
   - Порядок чтения: нет namespace → EMPTY; нет `ver` → EMPTY; `ver != STORE_VERSION` → CORRUPT;
     любой отсутствующий ключ → CORRUPT. **При CORRUPT никогда не стирать автоматически.**
   - Когда появится `garden_t`, сериализовать надо **его**, а не отдельный `plant_t`:
     plant + library + `next_id` + `rng_state` (без `rng_state` ломается детерминизм).
   - Известное ограничение: NVS гарантирует целостность отдельного ключа, но не транзакцию по 22
     ключам. Обрыв питания посреди `store_save` может оставить смесь старого и нового. Для v0.1
     приемлемо (сохранение по событиям, не по тику); настоящее решение — два слота + номер
     последовательности, записываемый последним.
   - Проверка: первый запуск → `created: <имя>`; RST → `restored: <то же имя>`; `erase-flash` →
     снова `created` (доказывает, что данные были во flash, а не в RAM).
4. Очередь событий `app_task` + FSM экранов (кнопки кормят очередь).
5. Оставшиеся драйверы: буззер, MPU6050, BME680 (OLED и кнопки готовы).
6. Deep sleep + catch-up path.
7. BLE meeting mode.
8. Корпус и батарея.

---

# Rules we learned

- Put `#include <stddef.h>` in any `.c` file that uses `NULL` (and for `offsetof`).
- Headers are not in `SRCS`; they are exposed via `INCLUDE_DIRS`.
- Each component is a folder under `components/` with its own `CMakeLists.txt`.
- Components list dependencies in `REQUIRES`.
- `typedef struct { ... } name_t;` is the standard C pattern for types.
- `sdkconfig` must match the board: changing the target with `set-target` deletes `sdkconfig` and `build/`.
- Check the target first: the PSRAM/Octal options only exist for esp32s3.
- `MINIMAL_BUILD` in `test_app` hides Kconfig options of components not in `REQUIRES`.
- A `test/` folder under a component needs its own `CMakeLists.txt`.
- `TEST_COMPONENTS` must be set **before** `include($ENV{IDF_PATH}/tools/cmake/project.cmake)`.
- `game_logic` must never include an ESP-IDF header — that is what makes host tests possible.
- Anything that must survive a reboot (especially `rng_state`) goes in the persisted struct.
- Persist a `version` field first and write a migration path before shipping any storage format.
- Never optimize struct size here; optimize storage-format stability instead.
- Кириллица в именах файлов: `drv_buttons.с` (U+0441) выглядит как `drv_buttons.c`, но CMake его
  не найдёт. Проверка: `printf '%s' имя | xxd`. Переименование: `mv drv_buttons.? drv_buttons.c`.
- `TEST_COMPONENTS` НЕ ограничивает сборку: IDF собирает все компоненты из `EXTRA_COMPONENT_DIRS`.
  Ограничивать через `set(COMPONENTS "main" <тестируемый>)` до `include(.../project.cmake)`.
- `unity_run_tests_by_tag(tag, invert)`: второй аргумент — invert, `true` = «всё, кроме этого тега».
- Тестовое приложение: `UNITY_BEGIN(); unity_run_all_tests(); UNITY_END();`.
  `unity_run_menu()` busy-wait'ит на UART и роняет task watchdog.
- `unity.h` сам `TEST_CASE` не объявляет: на устройстве он приходит из `unity_test_runner.h`,
  который подключает `unity_config.h` при `CONFIG_UNITY_ENABLE_IDF_TEST_RUNNER`.
- `clang` в PATH — кросс-компилятор Espressif под RISC-V. Для хоста `/usr/bin/cc`, иначе бинарник
  не запускается (`exec format error`).
- Хостовые тесты `game_logic`: раннер IDF через `cc` не собирается (нужны `esp_system.h`/`freertos`),
  а `--preview set-target linux` в 6.1.1 падает на `esp_hal_ana_cmpr`. Рабочий путь — ванильная
  `unity.c` + shim для `TEST_CASE` (пока не заведён).
- VS Code: open the project folder itself (not the parent), then run
  `C/C++: Reset IntelliSense Database`. The compiler in `.vscode/settings.json` must be
  `xtensa-esp32s3-elf-gcc`.

# Useful commands

```sh
. ~/.espressif/v6.1.1/esp-idf/export.sh
cd "/Users/hazobaykulov/www/C/chimera-software"
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash monitor
idf.py menuconfig
grep -E '^CONFIG_IDF_TARGET=|^CONFIG_ESPTOOLPY_FLASHSIZE=|^CONFIG_SPIRAM=' sdkconfig

# tests
cd test_app && idf.py -p /dev/cu.usbmodemXXXX flash monitor
```
