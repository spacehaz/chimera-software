#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "u8g2.h"
#include "esp_log.h"

// дисплей
#define I2C_SDA_PIN     8
#define I2C_SCL_PIN     9
#define OLED_I2C_ADDR   0x3C

// датчики движения
#define I2C_SDA_PIN_ACC 1
#define I2C_SCL_PIN_ACC 2
#define MPU6050_ADDR    0x68

/* ---- геометрия спрайта и тайминги ------------------------------------ */
#define SRC_W           32
#define SRC_H           32
#define PLANT_SCALE     2
#define PLANT_W         (SRC_W * PLANT_SCALE)   /* 64 */
#define PLANT_H         (SRC_H * PLANT_SCALE)   /* 64 */
#define PLANT_X         ((128 - PLANT_W) / 2)   /* 32 — по центру */
#define PLANT_Y         (-6)                    /* верхние пустые поля уходят, низ горшка на y=50 */
#define FRAME_MS        150
#define MPU6050_REG_WHO_AM_I  0x75


// вопрос как мы их определяем
#define MPU6050_REG_SMPLRT_DIV     0x19
#define MPU6050_REG_CONFIG         0x1A
#define MPU6050_REG_GYRO_CONFIG    0x1B
#define MPU6050_REG_ACCEL_CONFIG   0x1C
#define MPU6050_REG_ACCEL_XOUT_H   0x3B
#define MPU6050_REG_PWR_MGMT_1     0x6B
#define MPU6050_REG_WHO_AM_I       0x75


static inline int16_t be16(const uint8_t *p)
{
    return (int16_t)(((uint16_t)p[0] << 8) | p[1]);
}

// для дисплея
static i2c_master_dev_handle_t i2c_dev;


// для акселерометра
static i2c_master_bus_handle_t s_bus_imu;
static i2c_master_dev_handle_t s_dev_imu;
static const char *TAG_IMU = "imu";



/* ---- кадры: 32x32, XBM, LSB = крайний левый пиксель ------------------ */
static const uint8_t monstera_0[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xE0, 0x07, 0x00, 0x00, 0xF0, 0x0F, 0x00, 0x00, 0xDC, 0x3B, 0x00, 0x00, 0xFC, 0x3F, 0x00,
    0x00, 0xDC, 0x3B, 0x00, 0x00, 0xF0, 0x0F, 0x00, 0xF0, 0xE1, 0x87, 0x0F, 0x98, 0xC3, 0xC3, 0x19,
    0xF8, 0x83, 0xC1, 0x1F, 0x98, 0x83, 0xC1, 0x19, 0xF0, 0x8F, 0xB1, 0x0F, 0x00, 0x8C, 0x09, 0x00,
    0x00, 0x90, 0x09, 0x00, 0x00, 0xB0, 0x05, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t monstera_1[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xC0, 0x0F, 0x00, 0x00, 0xE0, 0x3F, 0x00, 0x00, 0xB0, 0x77, 0x00, 0x00, 0xF0, 0x7F, 0x00,
    0x00, 0xB0, 0x77, 0x00, 0x00, 0xE0, 0x3F, 0x00, 0xE0, 0xC3, 0x0F, 0x1F, 0x70, 0x8F, 0x87, 0x17,
    0xF0, 0x0F, 0x82, 0x1F, 0x70, 0x0F, 0x82, 0x17, 0xE0, 0x9F, 0x43, 0x1F, 0x00, 0x90, 0x31, 0x00,
    0x00, 0x90, 0x09, 0x00, 0x00, 0xB0, 0x05, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t monstera_2[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F, 0x00,
    0x00, 0xC0, 0x7F, 0x00, 0x00, 0x60, 0xCE, 0x00, 0x00, 0xE0, 0xFF, 0x00, 0x00, 0x60, 0xCE, 0x00,
    0x00, 0xC0, 0x7F, 0x00, 0xE0, 0x83, 0x3F, 0x00, 0x70, 0x0F, 0x0E, 0x1E, 0xF0, 0x0F, 0x04, 0x0F,
    0x70, 0x0F, 0x06, 0x1F, 0xE0, 0x0F, 0x02, 0x0F, 0x00, 0x10, 0xC2, 0x1E, 0x00, 0x10, 0x32, 0x00,
    0x00, 0x90, 0x33, 0x00, 0x00, 0xA0, 0x0D, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t monstera_3[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xC0, 0x0F, 0x00, 0x00, 0xE0, 0x3F, 0x00, 0x00, 0xB0, 0x77, 0x00, 0x00, 0xF0, 0x7F, 0x00,
    0x00, 0xB0, 0x77, 0x00, 0x00, 0xE0, 0x3F, 0x00, 0xF0, 0xC1, 0x0F, 0x1F, 0x98, 0x83, 0x87, 0x17,
    0xF8, 0x03, 0x82, 0x1F, 0x98, 0x03, 0x82, 0x17, 0xF0, 0x8F, 0x43, 0x1F, 0x00, 0x8C, 0x31, 0x00,
    0x00, 0x90, 0x09, 0x00, 0x00, 0xB0, 0x05, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t monstera_4[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xF0, 0x03, 0x00, 0x00, 0xFC, 0x07, 0x00, 0x00, 0xEE, 0x0D, 0x00, 0x00, 0xFE, 0x0F, 0x00,
    0x00, 0xEE, 0x0D, 0x00, 0x00, 0xFC, 0x07, 0x00, 0xF8, 0xF0, 0xC3, 0x07, 0xE8, 0xE1, 0xF1, 0x0E,
    0xF8, 0x41, 0xF0, 0x0F, 0xE8, 0x41, 0xF0, 0x0E, 0xF8, 0xC2, 0xF9, 0x07, 0x00, 0x8C, 0x09, 0x00,
    0x00, 0x8C, 0x05, 0x00, 0x00, 0x90, 0x07, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t monstera_5[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xF0, 0x03, 0x00, 0x00, 0xFC, 0x07, 0x00, 0x00, 0xEE, 0x0D, 0x00, 0x00, 0xFE, 0x0F, 0x00,
    0x00, 0xEE, 0x0D, 0x00, 0x00, 0xFC, 0x07, 0x00, 0xF0, 0xF1, 0x83, 0x0F, 0x98, 0xE3, 0xC1, 0x19,
    0xF8, 0x43, 0xC0, 0x1F, 0x98, 0x43, 0xC0, 0x19, 0xF0, 0xCF, 0xB1, 0x0F, 0x00, 0x8C, 0x09, 0x00,
    0x00, 0x90, 0x09, 0x00, 0x00, 0xB0, 0x05, 0x00, 0x00, 0xA0, 0x03, 0x00, 0x80, 0xFF, 0xFF, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0x03, 0x70, 0x00, 0x00, 0xF3, 0x77, 0x00,
    0x00, 0xF2, 0x37, 0x00, 0x00, 0xF2, 0x37, 0x00, 0x00, 0x02, 0x30, 0x00, 0x00, 0xFC, 0x0F, 0x00,
    0x00, 0xFC, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

/* Таблица указателей: два const — сами указатели тоже read-only (flash). */
static const uint8_t *const monstera_frames[] = {
    monstera_0, monstera_1, monstera_2, monstera_3, monstera_4, monstera_5,
};
#define MONSTERA_FRAME_COUNT (sizeof(monstera_frames) / sizeof(monstera_frames[0]))


static void draw_xbm_2x(u8g2_t *u8g2, int16_t x0, int16_t y0,
                        uint8_t w, uint8_t h, const uint8_t *xbm) {
    const uint8_t bytes_per_row = (w + 7) / 8;
    for (uint8_t y = 0; y < h; y++) {
        for (uint8_t x = 0; x < w; x++) {
            const uint8_t byte = xbm[y * bytes_per_row + (x >> 3)];
            if (byte & (1U << (x & 7))) {
                u8g2_DrawBox(u8g2, x0 + x * 2, y0 + y * 2, 2, 2);
            }
        }
    }
}




// Функция создания второй шины (для акселерометр)
static esp_err_t imu_bus_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_1,          /* НЕ 0 — он занят дисплеем */
        .sda_io_num = I2C_SDA_PIN_ACC,
        .scl_io_num = I2C_SCL_PIN_ACC,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus_imu);
    if (err != ESP_OK) {
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = MPU6050_ADDR,
        .scl_speed_hz = 100000,         /* 100 кГц на время отладки */
    };
    return i2c_master_bus_add_device(s_bus_imu, &dev_cfg, &s_dev_imu);
}


//Функция скана — она не знает про MPU6050 вообще, просто перебирает адреса:
static void i2c_scan(i2c_master_bus_handle_t bus)
{
    const char *tag = "scan";
    int found = 0;

    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        if (i2c_master_probe(bus, addr, 50) == ESP_OK) {
            ESP_LOGI(tag, "  -> device at 0x%02X", addr);
            found++;
        }
    }

    if (found == 0) {
        ESP_LOGW(tag, "  -> nothing found on bus");
    }
}

/* Записать один байт в регистр reg. */
static esp_err_t mpu_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t tx[2] = { reg, val };
    return i2c_master_transmit(s_dev_imu, tx, sizeof(tx), 100);
}

/* Прочитать len байт подряд, начиная с регистра reg. */
static esp_err_t mpu_read_regs(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_dev_imu, &reg, 1, buf, len, 100);
}

/* Записать значение в регистр и убедиться, что чип его принял. */
static esp_err_t mpu_write_and_verify(uint8_t reg, uint8_t val, const char *name)
{
    esp_err_t err = mpu_write_reg(reg, val);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_IMU, "%s write failed: %s", name, esp_err_to_name(err));
        return err;
    }

    uint8_t back = 0;
    err = mpu_read_regs(reg, &back, 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_IMU, "%s read-back failed: %s", name, esp_err_to_name(err));
        return err;
    }

    if (back != val) {
        ESP_LOGE(TAG_IMU, "%s mismatch: wrote 0x%02X, read 0x%02X", name, val, back);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG_IMU, "%s = 0x%02X ok", name, val);
    return ESP_OK;
}

// - mpu_write_reg(reg, val) — та функция из блока 2. Здесь она наконец используется, и предупреждение defined but not used исчезнет.
// - uint8_t back = 0; — инициализация нулём обязательна, как и с who. Иначе при неудачном чтении увидишь мусор и будешь думать, что чип врёт.
// - mpu_read_regs(reg, &back, 1) — читаем тот же регистр, в который писали. Это и есть проверка.
// - back != val — сравнение. Если не совпало, возвращаем ESP_FAIL. Важно: ESP_FAIL — это просто «не получилось», общий код ошибки. Используем его, потому что esp_err_t требует какого-то значения, а конкретной ошибки здесь нет — мы сами придумали условие.
// - ESP_LOGI(TAG_IMU, "%s = 0x%02X ok", ...) — печатаем подтверждение. %s подставит имя регистра, 0x%02X — значение двумя hex-цифрами заглавными. Когда в логе будет пять строк ... ok, ты одним взглядом поймёшь, что конфигурация применилась.





/* Снять чип со сна и дождаться, пока гироскоп запустится. */
static esp_err_t mpu_wake(void)
{
    /* 0x01: бит SLEEP (0x40) в нуле, биты CLKSEL = 1 → такт от PLL
       гироскопа X. Это точнее внутреннего RC-генератора. */
    esp_err_t err = mpu_write_reg(MPU6050_REG_PWR_MGMT_1, 0x01);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_IMU, "wake write failed: %s", esp_err_to_name(err));
        return err;
    }

    /* Гироскопу нужно время на раскрутку MEMS после выхода из сна. */
    vTaskDelay(pdMS_TO_TICKS(100));

    for (int attempt = 1; attempt <= 5; attempt++) {
        uint8_t pwr = 0xFF;
        err = mpu_read_regs(MPU6050_REG_PWR_MGMT_1, &pwr, 1);
        if (err != ESP_OK) {
            ESP_LOGE(TAG_IMU, "PWR_MGMT_1 read failed: %s", esp_err_to_name(err));
            return err;
        }

        /* Бит 6 — SLEEP. Должен быть 0. */
        if ((pwr & 0x40) == 0) {
            ESP_LOGI(TAG_IMU, "awake, PWR_MGMT_1 = 0x%02X", pwr);
            return ESP_OK;
        }

        ESP_LOGW(TAG_IMU, "still asleep (0x%02X), retry %d", pwr, attempt);
        mpu_write_reg(MPU6050_REG_PWR_MGMT_1, 0x01);
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    ESP_LOGE(TAG_IMU, "cannot wake chip");
    return ESP_FAIL;
}


// Разбор нестандартных мест:
// pwr & 0x40 — побитовое И с маской. 0x40 = 0100 0000, единица ровно в шестом бите. Результат будет 0x40, если бит стоит, и 0 если нет — независимо от остальных бит в байте. Так проверяют один флаг, не трогая соседние. Это тот же приём, что | в be16, только наоборот.
// Цикл на 5 попыток — не от пессимизма. Некоторые экземпляры и клоны при первом включении после долгого лежания отвечают с задержкой, и одна запись может потеряться. Повтор стоит копейки, а от «то работает, то нет» избавляет.
// vTaskDelay(pdMS_TO_TICKS(100)) — эта пауза обязательна. pdMS_TO_TICKS переводит миллисекунды в тики планировщика (у тебя CONFIG_FREERTOS_HZ=100, то есть 1 тик = 10 мс). vTaskDelay отдаёт управление планировщику — другие задачи (в том числе анимация) в это время живут. Никогда не заменяй это на «пустой цикл ожидания»: на ESP32 busy-wait может подвесить watchdog.
// Почему 0x01, а не 0x00. Биты [2:0] регистра — выбор источника тактирования. 0 — внутренний RC, он плывёт по частоте, и гироскоп вместе с ним. 1 — PLL гироскопа X, стабильнее. Потери тут нет, а точность заметно лучше.

static esp_err_t mpu_configure(void)
{
    /* DLPF: аксель 44 Гц, гиро 42 Гц. Гасит дрожание рук и вибрацию стола. */
    if (mpu_write_and_verify(MPU6050_REG_CONFIG, 0x03, "CONFIG") != ESP_OK) return ESP_FAIL;

    /* 1000 / (1 + 9) = 100 Гц выборки. Нам хватает с запасом. */
    if (mpu_write_and_verify(MPU6050_REG_SMPLRT_DIV, 0x09, "SMPLRT_DIV") != ESP_OK) return ESP_FAIL;

    /* ±2 g: 16384 единицы на 1 g. Максимальное разрешение. */
    if (mpu_write_and_verify(MPU6050_REG_ACCEL_CONFIG, 0x00, "ACCEL_CONFIG") != ESP_OK) return ESP_FAIL;

    /* ±250 °/с: 131 единица на 1 °/с. */
    if (mpu_write_and_verify(MPU6050_REG_GYRO_CONFIG, 0x00, "GYRO_CONFIG") != ESP_OK) return ESP_FAIL;

    return ESP_OK;
}


typedef struct {
    int16_t ax, ay, az;
    int16_t gx, gy, gz;
    int16_t temp_raw;
} mpu_sample_t;

/* Одно "атомарное" чтение всех осей и температуры. */
static esp_err_t mpu_read_sample(mpu_sample_t *s)
{
    uint8_t b[14];

    esp_err_t err = mpu_read_regs(MPU6050_REG_ACCEL_XOUT_H, b, sizeof(b));
    if (err != ESP_OK) {
        return err;
    }

    s->ax       = be16(&b[0]);    /* байты 0..1  */
    s->ay       = be16(&b[2]);    /* байты 2..3  */
    s->az       = be16(&b[4]);    /* байты 4..5  */
    s->temp_raw = be16(&b[6]);    /* байты 6..7  */
    s->gx       = be16(&b[8]);    /* байты 8..9  */
    s->gy       = be16(&b[10]);   /* байты 10..11 */
    s->gz       = be16(&b[12]);   /* байты 12..13 */

    return ESP_OK;
}

// Разбор:
// typedef struct { ... } mpu_sample_t; — своя структура для одного замера. Зачем не семь отдельных переменных: так получается одно имя для всего набора, и его удобно передать в другую функцию (draw, game_logic), когда начнёшь выводить на экран. Плюс компилятор проверит, что ты передаёшь именно замер, а не что попало.
// b[14] — массив на стеке, 14 байт. Маленький, ничего страшного.
// Почему 14, а не 7×2. Потому что sizeof(b) = 14, и один вызов читает всё разом. Все семь значений из одного момента времени. Если читать по очереди, между первым и последним пройдёт пара миллисекунд — когда плату тряхнут, ax будет из одного момента, az из другого, и модуль ускорения (который на следующем шаге) посчитается неверно.
// be16(&b[0]) — вот здесь работает функция из блока 1. &b[0] — адрес первого байта, &b[2] — третьего, и так далее. Функция склеивает пару и возвращает int16_t уже со знаком.
// int16_t ax, ay, az; в одной строке — три поля одного типа, это не «стиль плохой», а обычная запись. int16_t здесь обязателен: акселерометр выдаёт от −32768 до 32767.


static void mpu_log_sample(void)
{
    mpu_sample_t s;
    esp_err_t err = mpu_read_sample(&s);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_IMU, "read sample failed: %s", esp_err_to_name(err));
        return;
    }

    /* Датчик температуры: градусы = raw / 340 + 36.53.
       Он греется от собственного кристалла, поэтому показывает на 2-4 °C
       выше комнаты. Для реальной температуры будет BME680. */
    const float temp_c = s.temp_raw / 340.0f + 36.53f;

    ESP_LOGI(TAG_IMU, "a=(%6d %6d %6d) g=(%6d %6d %6d) t=%.1f C",
             s.ax, s.ay, s.az, s.gx, s.gy, s.gz, temp_c);
}


// - mpu_sample_t s; — не инициализирую: все поля заполнит mpu_read_sample, а если она вернёт ошибку, мы до печати не дойдём.
// - &s — передаём адрес структуры, функция заполняет её по месту. Это «выходной параметр»: в C из функции вернуть два значения нельзя, поэтому одно возвращает return, остальное — через указатель. Твоя plant_t в CLAUDE.md (gl_step(garden_t *g, ...)) устроена ровно так же.
// - 340.0f и 36.53f — суффикс f важен: без него число считается double, и на esp32 компилятор начнёт дёргать 64-битную математику. С f — 32-битная, аппаратная.
// - %6d — число минимум в 6 знаков, выровнено вправо. Поэтому колонки не дёргаются при смене знака, и глазами видно, как цифры меняются.
// - %6d и int16_t — тут тонкость: int16_t при передаче в вариативную функцию (ESP_LOGI — это printf-подобная) продвигается до int. Спецификатор %d ждёт int. Всё сходится, предупреждений не будет.
// - %.1f — одно число после точки.

/* Прочитать WHO_AM_I и объяснить результат в логе. */
static esp_err_t mpu_identity(void)
{
    uint8_t who = 0;
    esp_err_t err = mpu_read_regs(MPU6050_REG_WHO_AM_I, &who, 1);

    if (err != ESP_OK) {
        ESP_LOGE(TAG_IMU, "WHO_AM_I read failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG_IMU, "WHO_AM_I = 0x%02X", who);

    switch (who) {
        case 0x68:
            ESP_LOGI(TAG_IMU, "MPU6050 detected");
            break;
        case 0x70:
            ESP_LOGW(TAG_IMU, "MPU6500 detected (compatible)");
            break;
        case 0x71:
            ESP_LOGW(TAG_IMU, "MPU9250 detected (compatible)");
            break;
        case 0x00:
        case 0xFF:
            ESP_LOGE(TAG_IMU, "chip answered but data is 0x%02X", who);
            return ESP_FAIL;
        default:
            ESP_LOGW(TAG_IMU, "unknown chip id 0x%02X", who);
            break;
    }
    return ESP_OK;
}


/* ---------------------------------------------------------------------- */

// --- АДАПТЕР МЕЖДУ БИБЛИОТЕКОЙ U8G2 И ДРАЙВЕРОМ I2C ESP-IDF v6.1 ---
static uint8_t u8g2_esp32_i2c_byte_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    static uint8_t buffer[132];
    static uint8_t buf_idx;

    switch (msg) {
        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_idx = 0;
            break;
        case U8X8_MSG_BYTE_SEND:
            memcpy(&buffer[buf_idx], arg_ptr, arg_int);
            buf_idx += arg_int;
            break;
        case U8X8_MSG_BYTE_END_TRANSFER:
            i2c_master_transmit(i2c_dev, buffer, buf_idx, 100);
            break;
        default:
            return 0;
    }
    return 1;
}

static uint8_t u8g2_esp32_gpio_and_delay_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    if (msg == U8X8_MSG_DELAY_MILLI) {
        vTaskDelay(pdMS_TO_TICKS(arg_int));
    }
    return 1;
}

/* Один кадр: очистить буфер, нарисовать спрайт, отправить на экран. */
_Static_assert(sizeof(monstera_0) == (SRC_W / 8) * SRC_H, "Frame size must be 128 bytes");


static void draw_plant(u8g2_t *u8g2, uint8_t frame) {
    u8g2_ClearBuffer(u8g2);

    /* 1. Рамка по всей ширине и высоте экрана */
    u8g2_DrawFrame(u8g2, 0, 0, 128, 64);

    /* 2. Горшок с растением в масштабе 2x (64x64) */
    draw_xbm_2x(u8g2, PLANT_X, PLANT_Y, SRC_W, SRC_H, monstera_frames[frame]);

    /* 3. Надпись в стиле комиксов снизу по центру */
    const char *msg = "Coming soon...";
    u8g2_SetFont(u8g2, u8g2_font_chikita_tr); /* компактный округлый комикс-шрифт */
    const u8g2_uint_t text_w = u8g2_GetStrWidth(u8g2, msg);
    u8g2_DrawStr(u8g2, (128 - text_w) / 2, 60, msg);

    u8g2_SendBuffer(u8g2);
}
// ------------------------------------------------------------------

void app_main(void) {
    // 1. Инициализация шины I2C (GPIO 8 и 9)
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus_handle));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_I2C_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &i2c_dev));

    // 2. Инициализация U8g2 для 1.3" экрана SH1106 (128x64)
    static u8g2_t u8g2;   /* static: 1 КБ буфера уезжает из стека в .bss */
    u8g2_Setup_sh1106_i2c_128x64_noname_f(
        &u8g2,
        U8G2_R0,
        u8g2_esp32_i2c_byte_cb,
        u8g2_esp32_gpio_and_delay_cb
    );
    u8x8_SetI2CAddress(&u8g2.u8x8, OLED_I2C_ADDR << 1);
    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);

    ESP_LOGI(TAG_IMU, "scanning bus 1 (SDA=%d, SCL=%d)",
            I2C_SDA_PIN_ACC, I2C_SCL_PIN_ACC);

    static bool imu_ok = false;

    esp_err_t err = imu_bus_init();
    if (err == ESP_OK) {
        i2c_scan(s_bus_imu);
        mpu_identity();
        if (mpu_wake() == ESP_OK && mpu_configure() == ESP_OK) {
            imu_ok = true;
        }
    } else {
        ESP_LOGE(TAG_IMU, "bus 1 init failed: %s", esp_err_to_name(err));
    }

    // 3. Анимация: номер кадра считается из прошедшего времени,
    //    поэтому задержки планировщика не накапливаются.
    const int64_t t_start_us = esp_timer_get_time();

    for (;;) {
        const int64_t elapsed_ms = (esp_timer_get_time() - t_start_us) / 1000;
        const uint8_t frame = (uint8_t)((elapsed_ms / FRAME_MS) % MONSTERA_FRAME_COUNT);

        if (imu_ok) {
            mpu_log_sample();
        }
        
        draw_plant(&u8g2, frame);
        vTaskDelay(pdMS_TO_TICKS(FRAME_MS));
    }
	
	
	
	
}