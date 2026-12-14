/**
 * @file Lesson11-Playback_After_Recording.ino
 * @brief Implements the runnable Arduino example and demonstrates the lesson workflow.
 *
 * This file belongs to the Lesson11-Playback_After_Recording course project. Comments explain the
 * teaching flow without changing the original program behavior.
 */

/*---------------------------------------------------------------
 * Lesson11-Playback After Recording Module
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

#include "bsp_i2c.h"        // i2c driver interface
/*
 *  By using this header file, one can obtain battery information, GPIO levels, 
 *  and set GPIO levels as well as the PWM duty cycle of the screen backlight.
 */
#include "bsp_stc8h1kxx.h"  

#include <ESP_I2S.h>        // ESP32 I2S Library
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

#define MAIN_INFO(fmt, ...)         PRINTF_INFO(fmt, ##__VA_ARGS__)   // Info level log macro
#define MAIN_ERROR(fmt, ...)        PRINTF_ERROR(fmt, ##__VA_ARGS__)  // Error level log macro
/* —————————————————————————————————————————————————————————————————————— 
                              GLOBAL VARIABLES 
————————————————————————————————————————————————————————————————————————— */

/* —————————————————————————————————————————————————————————————————————— 
                             FUNCTION PROTOTYPES 
————————————————————————————————————————————————————————————————————————— */

/* —————————————————————————————————————————————————————————————————————— 
                                  FUNCTIONS 
————————————————————————————————————————————————————————————————————————— */

/*microphone*/
static I2SClass i2s_mic; // Create an I2SClass microphone instance
/*loudspeaker*/
static I2SClass i2s_spk; // Create an I2SClass speaker instance

static bool audio_ready = false;

/**
 * @brief Perform the recording operation used by this lesson.
 *
 * Called from the application flow when this operation is required.
 *
 * @return Nothing.
 */
void recording()
{
    constexpr size_t header_bytes = 44;
    constexpr size_t startup_samples = 2000;
    size_t wav_size = 0;
    Serial.println("Recording 5 seconds of audio data...");
    uint8_t *wav = i2s_mic.recordWAV(5, &wav_size);
    if (!wav || wav_size <= header_bytes + startup_samples * sizeof(int16_t)) {
        MAIN_ERROR("Recording failed: %d", i2s_mic.lastError());
        free(wav);
        return;
    }

    const int16_t *samples = reinterpret_cast<const int16_t *>(wav + header_bytes) + startup_samples;
    const size_t count = (wav_size - header_bytes) / sizeof(int16_t) - startup_samples;
    int peak = 0;
    for (size_t index = 0; index < count; ++index) {
        peak = max(peak, abs(static_cast<int>(samples[index])));
    }
    const float gain = peak ? min(20.0f, 32767.0f / peak) : 1.0f;
    Serial.printf("Recorded %zu samples for playback, peak=%d\n", count, peak);
    if (stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_ENABLE) != ESP_OK) {
        MAIN_ERROR("Cannot enable speaker");
        free(wav);
        return;
    }
    delay(500);
    int16_t stereo[512];
    size_t played = 0;
    while (played < count) {
        const size_t frames = min(count - played, sizeof(stereo) / (2 * sizeof(int16_t)));
        for (size_t index = 0; index < frames; ++index) {
            const int16_t sample = static_cast<int16_t>(samples[played + index] * gain);
            stereo[2 * index] = stereo[2 * index + 1] = sample;
        }
        const size_t bytes = frames * 2 * sizeof(int16_t);
        if (i2s_spk.write(reinterpret_cast<uint8_t *>(stereo), bytes) != bytes) {
            MAIN_ERROR("I2S playback failed: %d", i2s_spk.lastError());
            break;
        }
        played += frames;
    }
    delay(150);
    stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_DISABLE);
    Serial.printf("Playback frames: %zu/%zu\n", played, count);
    free(wav);
}

/**
 * @brief Initialize mic loudspeaker init and leave it ready for later operations.
 *
 * Called during application startup before the feature is used.
 *
 * @return Nothing.
 */
void mic_loudspeaker_init()
{
    stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_DISABLE);   // Disable audio power
    
    i2s_mic.setPinsPdmRx(MIC_GPIO_CLK, MIC_GPIO_SDIN); // Configure pins for microphone input
    // Start I2S at 16 kHz frequency, 16-bit depth, mono
    if (!i2s_mic.begin(I2S_MODE_PDM_RX, 16000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
        Serial.println("PDM input initialization failed!");
        while (1) delay(1000);  // Halt execution
    }
    
    i2s_spk.setPins(AUDIO_GPIO_BCLK, AUDIO_GPIO_LRCLK, AUDIO_GPIO_SDATA);  // BCLK, LRCLK, DOUT
    if (!i2s_spk.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        Serial.println("I2S output mode initialization failed!");
        while (1) delay(1000);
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

    if (i2c_init(I2C_GPIO_SCL, I2C_GPIO_SDA) != ESP_OK) {
        MAIN_ERROR("I2C initialization failed");
        return;
    }

    mic_loudspeaker_init();
    audio_ready = true;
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
  
    /* Uncomment this code and comment 'recording()' to play the "hello" audio */
    // stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_ENABLE);
    // i2s_spk.write(Audio, sizeof(Audio));
    // stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, AUDIO_POWER_DISABLE);
    // delay(1000);

    if (audio_ready) recording();
    else delay(1000);
}
