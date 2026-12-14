/**
 * @file Lesson12-Playing_Loca_Music_from_SD_Card.ino
 * @brief Implements the runnable Arduino example and demonstrates the lesson workflow.
 *
 * This file belongs to the Lesson12-Playing_Loca_Music_from_SD_Card course project. Comments explain the
 * teaching flow without changing the original program behavior.
 */

/*---------------------------------------------------------------
 * Lesson12-Playing Loca Music From Sd Card Module
 * Keep the related declarations and implementation details together.
 *--------------------------------------------------------------*/

/* —————————————————————————————————————————————————————————————————————— 
                                 INCLUDES 
————————————————————————————————————————————————————————————————————————— */
#include "board_config.h"   // board pin define
#include <Arduino.h>        // Arduino core library. Must be placed at the very top to ensure recognition of Arduino APIs

#include <string.h>         // Include standard string manipulation functions
#include <esp_log.h>        // ESP-IDF logging library
#include <esp_err.h>        // ESP-IDF error codes

#include <ESP_I2S.h>        // ESP32 I2S Library

#include <sys/unistd.h>         // Include system calls for file handling
#include <sys/stat.h>           // Include functions for file status and permissions
#include <esp_vfs_fat.h>        // Include ESP-IDF FAT filesystem support for SD card
#include <sdmmc_cmd.h>          // Include SDMMC card command definitions and helpers
#include <driver/sdmmc_host.h>  // Include SDMMC host driver for SD card communication

#include "bsp_i2c.h"        // i2c driver interface
/*
 *  By using this header file, one can obtain battery information, GPIO levels, 
 *  and set GPIO levels as well as the PWM duty cycle of the screen backlight.
 */
#include "bsp_stc8h1kxx.h" 
/* —————————————————————————————————————————————————————————————————————— 
                                DEFINITIONS 
————————————————————————————————————————————————————————————————————————— */
#define PRINTF_ORIGINAL(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__);
#define PRINTF_PRINT(fmt, ...)    Serial.print(fmt);
#define PRINTF_LN(fmt, ...)       Serial.println(fmt);

#define PRINTF_ERROR(fmt, ...)      do { \
                                        Serial.print("[ERROR] "); \
                                        Serial.printf(fmt, ##__VA_ARGS__); \
                                        Serial.print("\r\n"); \
                                    } while(0)  
#define PRINTF_WARN(fmt, ...)       do { \
                                        Serial.print("[WARN] "); \
                                        Serial.printf(fmt, ##__VA_ARGS__); \
                                        Serial.print("\r\n"); \
                                    } while(0)  
#define PRINTF_INFO(fmt, ...)       do { \
                                        Serial.print("[INFO] "); \
                                        Serial.printf(fmt, ##__VA_ARGS__); \
                                        Serial.print("\r\n"); \
                                    } while(0)  
#define PRINTF_DEBUG(fmt, ...)      do { \
                                        Serial.print("[DEBUG] "); \
                                        Serial.printf(fmt, ##__VA_ARGS__); \
                                        Serial.print("\r\n"); \
                                    } while(0)

#define AUDIO_INFO(fmt, ...)        PRINTF_INFO(fmt, ##__VA_ARGS__)   // Info level log macro
#define AUDIO_ERROR(fmt, ...)       PRINTF_ERROR(fmt, ##__VA_ARGS__)  // Error level log macro

#define SD_INFO(fmt, ...)           PRINTF_INFO(fmt, ##__VA_ARGS__) 
#define SD_ERROR(fmt, ...)          PRINTF_ERROR(fmt, ##__VA_ARGS__)



#define EXAMPLE_MAX_CHAR_SIZE 64   // Maximum character buffer size for file read/write operations
#define SD_MOUNT_POINT "/sdcard"   // Default SD card mount point path
/* —————————————————————————————————————————————————————————————————————— 
                              GLOBAL VARIABLES 
————————————————————————————————————————————————————————————————————————— */
static sdmmc_card_t *card;
const char sd_mount_point[] = SD_MOUNT_POINT;

static I2SClass i2s_spk;

struct WavInfo {
    uint16_t channels;
    uint32_t sample_rate;
    uint16_t bits_per_sample;
    uint16_t block_align;
    uint32_t data_size;
    long data_offset;
};

bool read_wav_info(FILE *file, WavInfo *info);
/* —————————————————————————————————————————————————————————————————————— 
                             FUNCTION PROTOTYPES 
————————————————————————————————————————————————————————————————————————— */

/* —————————————————————————————————————————————————————————————————————— 
                                  FUNCTIONS 
————————————————————————————————————————————————————————————————————————— */

/**
 * @brief Initialize SD init and leave it ready for later operations.
 *
 * Called during application startup before the feature is used.
 *
 * @return Result produced by the operation; see the function body for its exact meaning.
 */
esp_err_t sd_init()
{
    esp_err_t err = ESP_OK;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        // if SD card file system format is not fat32, mount failed unless ".format_if_mount_failed = true".
        .format_if_mount_failed = false,    
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_host_t host =  SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = 10000;

    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_config.clk = (gpio_num_t)SD_GPIO_MMC_CLK;
    slot_config.cmd = (gpio_num_t)SD_GPIO_MMC_CMD;
    slot_config.d0 = (gpio_num_t)SD_GPIO_MMC_D0;
    slot_config.width = 1;  // Use one-bit SDIO mode.
    slot_config.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    SD_INFO("Mounting filesystem");
    err = esp_vfs_fat_sdmmc_mount(sd_mount_point, &host, &slot_config, &mount_config, &card);
    if (err != ESP_OK) {
        if (err == ESP_FAIL) {
            SD_INFO("Failed to mount filesystem. "
                     "If you want the card to be formatted, set the EXAMPLE_FORMAT_IF_MOUNT_FAILED menuconfig option.");
        } else {
            SD_INFO("Failed to initialize the card (%s). "
                     "Make sure SD card lines have pull-up resistors in place.", esp_err_to_name(err));
        }
        return err;
    }
    SD_INFO("Filesystem mounted");
    sdmmc_card_print_info(stdout, card);
    return err;
}

/**
 * @brief Perform the format SD card operation used by this lesson.
 *
 * Called from the application flow when this operation is required.
 *
 * @return Result produced by the operation; see the function body for its exact meaning.
 */
esp_err_t format_sd_card()
{
    esp_err_t err = ESP_OK;
    err = esp_vfs_fat_sdcard_format(sd_mount_point, card);
    if (err != ESP_OK)
    {
        SD_ERROR("Failed to format FATFS (%s)", esp_err_to_name(err));
        return err;
    }
    return err;
}

/**
 * @brief Perform the validate WAV header operation used by this lesson.
 *
 * Called from the application flow when this operation is required.
 *
 * @param file Value supplied by the caller for this operation.
 *
 * @return Result produced by the operation; see the function body for its exact meaning.
 */
static uint16_t read_le16(const uint8_t *data)
{
    return static_cast<uint16_t>(data[0]) |
           (static_cast<uint16_t>(data[1]) << 8);
}

static uint32_t read_le32(const uint8_t *data)
{
    return static_cast<uint32_t>(data[0]) |
           (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) |
           (static_cast<uint32_t>(data[3]) << 24);
}

bool read_wav_info(FILE *file, WavInfo *info)
{
    if (file == nullptr || info == nullptr)
    {
        AUDIO_ERROR("Invalid WAV parser argument");
        return false;
    }
    *info = {};

    const long original_position = ftell(file);
    if (original_position == -1)
    {
        AUDIO_ERROR("Cannot get current file position");
        return false;
    }
    if (fseek(file, 0, SEEK_SET) != 0)
    {
        AUDIO_ERROR("Cannot seek to file beginning");
        return false;
    }

    uint8_t riff_header[12];
    if (fread(riff_header, 1, sizeof(riff_header), file) != sizeof(riff_header) ||
        memcmp(riff_header, "RIFF", 4) != 0 || memcmp(riff_header + 8, "WAVE", 4) != 0)
    {
        AUDIO_ERROR("Invalid RIFF/WAVE header");
        fseek(file, original_position, SEEK_SET);
        return false;
    }

    bool fmt_found = false;
    bool data_found = false;
    uint16_t audio_format = 0;
    uint8_t chunk_header[8];

    while (fread(chunk_header, 1, sizeof(chunk_header), file) == sizeof(chunk_header))
    {
        const uint32_t chunk_size = read_le32(chunk_header + 4);
        const long chunk_data_offset = ftell(file);
        if (chunk_data_offset < 0) {
            break;
        }

        if (memcmp(chunk_header, "fmt ", 4) == 0)
        {
            if (chunk_size < 16) {
                break;
            }
            uint8_t fmt_data[16];
            if (fread(fmt_data, 1, sizeof(fmt_data), file) != sizeof(fmt_data)) {
                break;
            }
            audio_format = read_le16(fmt_data);
            info->channels = read_le16(fmt_data + 2);
            info->sample_rate = read_le32(fmt_data + 4);
            info->block_align = read_le16(fmt_data + 12);
            info->bits_per_sample = read_le16(fmt_data + 14);
            fmt_found = true;
        }
        else if (memcmp(chunk_header, "data", 4) == 0)
        {
            info->data_offset = chunk_data_offset;
            info->data_size = chunk_size;
            data_found = true;
            break;
        }

        const uint32_t padded_size = chunk_size + (chunk_size & 1U);
        if (padded_size < chunk_size || padded_size > static_cast<uint32_t>(LONG_MAX) ||
            chunk_data_offset > LONG_MAX - static_cast<long>(padded_size) ||
            fseek(file, chunk_data_offset + static_cast<long>(padded_size), SEEK_SET) != 0)
        {
            break;
        }
    }

    const uint16_t expected_block_align = static_cast<uint16_t>(
        info->channels * (info->bits_per_sample / 8)
    );
    const bool supported_bits = info->bits_per_sample == 8 || info->bits_per_sample == 16 ||
                                info->bits_per_sample == 24 || info->bits_per_sample == 32;
    const bool valid = fmt_found && data_found && audio_format == 1 &&
                       (info->channels == 1 || info->channels == 2) &&
                       info->sample_rate > 0 && supported_bits &&
                       info->block_align == expected_block_align && expected_block_align > 0;

    fseek(file, original_position, SEEK_SET);
    if (!valid)
    {
        AUDIO_ERROR("Unsupported or incomplete PCM WAV metadata");
        return false;
    }

    AUDIO_INFO(
        "WAV File Info: %u channels, %lu Hz, %u bits, %lu bytes data",
        info->channels, static_cast<unsigned long>(info->sample_rate),
        info->bits_per_sample, static_cast<unsigned long>(info->data_size)
    );
    return true;
}

/**
 * @brief Perform the audio play WAV SD operation used by this lesson.
 *
 * Called from the application flow when this operation is required.
 *
 * @param filename Value supplied by the caller for this operation.
 *
 * @return Result produced by the operation; see the function body for its exact meaning.
 */
esp_err_t Audio_play_wav_sd(const char *filename)
{
    FILE *file = fopen(filename, "rb");
    if (!file) {
        AUDIO_ERROR("Cannot open %s", filename);
        return ESP_ERR_NOT_FOUND;
    }
    WavInfo info = {};
    if (!read_wav_info(file, &info) || info.data_size % info.block_align != 0 ||
        fseek(file, info.data_offset, SEEK_SET) != 0) {
        fclose(file);
        return ESP_ERR_INVALID_ARG;
    }

    i2s_spk.setPins(AUDIO_GPIO_BCLK, AUDIO_GPIO_LRCLK, AUDIO_GPIO_SDATA);
    if (!i2s_spk.begin(I2S_MODE_STD, info.sample_rate, I2S_DATA_BIT_WIDTH_16BIT,
                       I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        fclose(file);
        return ESP_FAIL;
    }
    esp_err_t result = stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_ENABLE);
    if (result == ESP_OK) delay(500);
    uint8_t input[1024];
    int16_t stereo[512];
    uint32_t remaining = info.data_size;
    const size_t sample_bytes = info.bits_per_sample / 8;
    while (remaining && result == ESP_OK) {
        const size_t frames = min(static_cast<size_t>(remaining / info.block_align),
                                  min(sizeof(input) / info.block_align, sizeof(stereo) / (2 * sizeof(int16_t))));
        const size_t bytes = frames * info.block_align;
        if (fread(input, 1, bytes, file) != bytes) {
            AUDIO_ERROR("Short SD read with %lu PCM bytes remaining", (unsigned long)remaining);
            result = ESP_FAIL;
            break;
        }
        for (size_t frame = 0; frame < frames; ++frame) {
            for (size_t channel = 0; channel < 2; ++channel) {
                const uint8_t *sample = input + frame * info.block_align +
                                        (info.channels == 2 ? channel * sample_bytes : 0);
                stereo[2 * frame + channel] = sample_bytes == 1 ?
                    (static_cast<int>(sample[0]) - 128) * 256 :
                    static_cast<int16_t>(read_le16(sample + sample_bytes - 2));
            }
        }
        const size_t out_bytes = frames * 2 * sizeof(int16_t);
        if (i2s_spk.write(reinterpret_cast<uint8_t *>(stereo), out_bytes) != out_bytes) {
            result = ESP_FAIL;
            break;
        }
        remaining -= bytes;
    }
    delay(150);
    const esp_err_t mute_result = stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_DISABLE);
    i2s_spk.end();
    fclose(file);
    if (result == ESP_OK) result = mute_result;
    if (result == ESP_OK) AUDIO_INFO("Playback complete: %lu PCM bytes", (unsigned long)info.data_size);
    return result;
}

/**
 * @brief Initialize SD card init and leave it ready for later operations.
 *
 * Called during application startup before the feature is used.
 *
 * @return Nothing.
 */
void sd_card_init(void)   // System initialization function
{
    esp_err_t err = ESP_OK;   // Variable to store error codes
    SD_INFO("----------SD card test program start----------\r\n");   // Print program start message
    // Initialize SD card
    err = sd_init();   // Call SD card initialization function
    // Check if initialization failed
    while (ESP_OK != err) { 
        SD_ERROR("%s initialization failed [ %s ]", "SD card", esp_err_to_name(err));   // Print module name and error description
        delay (1000);
        err = sd_init();   // Call SD card initialization function
    }
}



/**
 * @brief Initialize the hardware and services required by this lesson.
 *
 * Called once by the Arduino runtime after power-up or reset.
 *
 * @return Nothing.
 */
void setup() {
    // put your setup code here, to run once:

    // Initialize the default Serial for debugging (UART0)
    Serial.begin(115200);
    
    if (i2c_init(I2C_GPIO_SCL, I2C_GPIO_SDA) != ESP_OK ||
        stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_DISABLE) != ESP_OK) {
        AUDIO_ERROR("Speaker power control initialization failed");
        return;
    }

    // Initialize sd card
    sd_card_init();   // Call initialization function to set up SD card and other components

    const esp_err_t result = Audio_play_wav_sd(SD_MOUNT_POINT "/huahai.wav");
    if (result != ESP_OK) AUDIO_ERROR("Playback failed: %s", esp_err_to_name(result));
}

/**
 * @brief Run the lesson's recurring application work.
 *
 * Called repeatedly by the Arduino runtime after setup completes.
 *
 * @return Nothing.
 */
void loop() {
    // put your main code here, to run repeatedly:
}
