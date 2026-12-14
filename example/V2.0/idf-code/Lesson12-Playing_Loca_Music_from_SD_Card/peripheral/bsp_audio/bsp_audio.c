/**
 * @file bsp_audio.c
 * @brief Teaching source for 5inch_P4_IDF_12_SD_Music_Playback.
 *
 * This file is part of the CrowPanel Advanced 5-inch ESP32-P4 course.
 * The comments explain module responsibilities and observable behavior
 * without changing the original program logic.
 */

/*————————————————————————————————————————Header file declaration————————————————————————————————————————*/
#include <errno.h>
#include <limits.h>
#include "esp_check.h"
#include "bsp_audio.h"

/*——————————————————————————————————————Header file declaration end——————————————————————————————————————*/

/*——————————————————————————————————————————Variable declaration—————————————————————————————————————————*/
i2s_chan_handle_t tx_chan;
/*————————————————————————————————————————Variable declaration end———————————————————————————————————————*/

/*—————————————————————————————————————————Functional function———————————————————————————————————————————*/

esp_err_t audio_init()
{
    esp_err_t err = ESP_OK;

    i2s_chan_config_t chan_cfg = {
        .id = I2S_NUM_1,
        .role = I2S_ROLE_MASTER,
        .dma_desc_num = 6,
        .dma_frame_num = 256,
        .auto_clear = true,
        .intr_priority = 0,
    };
    err = i2s_new_channel(&chan_cfg, &tx_chan, NULL);
    if (err != ESP_OK)
        return err;
    i2s_std_config_t std_cfg = {
        .clk_cfg = {
            .sample_rate_hz = 16000,
            .clk_src = I2S_CLK_SRC_DEFAULT,
            .mclk_multiple = I2S_MCLK_MULTIPLE_256,
        },
        .slot_cfg = {
            .data_bit_width = I2S_DATA_BIT_WIDTH_16BIT,
            .slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO,
            .slot_mode = I2S_SLOT_MODE_STEREO,
            .slot_mask = I2S_STD_SLOT_BOTH,
            .ws_width = I2S_DATA_BIT_WIDTH_16BIT,
            .ws_pol = false,
            .bit_shift = true,
            .left_align = true,
            .big_endian = false,
            .bit_order_lsb = false,
        },
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = AUDIO_GPIO_BCLK,
            .ws = AUDIO_GPIO_LRCLK,
            .dout = AUDIO_GPIO_SDATA,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    err = i2s_channel_init_std_mode(tx_chan, &std_cfg);
    if (err != ESP_OK)
        return err;
    err = i2s_channel_enable(tx_chan);
    if (err != ESP_OK)
        return err;
    return err;
}

/**
 * @brief Perform the audio ctrl init operation.
 *
 * Called during application startup before the related peripheral is used.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t audio_ctrl_init()
{
    return ESP_OK;
}

/**
 * @brief Perform the set Audio ctrl operation.
 *
 * Called by the application when this module operation is required.
 * @param state Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t set_Audio_ctrl(bool state)
{
    return stc8_gpio_set_level(STC8_GPIO_OUT_AUDIO_SD, state ? 0 : 1);
}

/**
 * @brief Perform the get audio handle operation.
 *
 * Called by the application when this module operation is required.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
i2s_chan_handle_t get_audio_handle()
{
    return tx_chan;
}

typedef struct {
    uint32_t sample_rate;
    uint32_t data_bytes;
    uint16_t channels;
    uint16_t bits;
    uint16_t frame_bytes;
} wav_info_t;

static uint16_t read_le16(const uint8_t *data)
{
    return data[0] | (uint16_t)data[1] << 8;
}

static uint32_t read_le32(const uint8_t *data)
{
    return read_le16(data) | (uint32_t)read_le16(data + 2) << 16;
}

static esp_err_t read_wav_info(FILE *file, wav_info_t *info)
{
    uint8_t riff[12];
    if (fread(riff, 1, sizeof(riff), file) != sizeof(riff) ||
        memcmp(riff, "RIFF", 4) || memcmp(riff + 8, "WAVE", 4)) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    uint16_t format = 0;
    uint8_t header[8];
    while (fread(header, 1, sizeof(header), file) == sizeof(header)) {
        const uint32_t chunk_bytes = read_le32(header + 4);
        if (memcmp(header, "data", 4) == 0) {
            const bool supported_bits = info->bits == 8 || info->bits == 16 ||
                                        info->bits == 24 || info->bits == 32;
            if (format != 1 || (info->channels != 1 && info->channels != 2) ||
                !supported_bits || info->frame_bytes != info->channels * (info->bits / 8) ||
                chunk_bytes == 0 || chunk_bytes % info->frame_bytes != 0) {
                return ESP_ERR_NOT_SUPPORTED;
            }
            info->data_bytes = chunk_bytes;
            return ESP_OK;
        }

        uint32_t consumed = 0;
        if (memcmp(header, "fmt ", 4) == 0) {
            uint8_t fmt[16];
            if (chunk_bytes < sizeof(fmt) || fread(fmt, 1, sizeof(fmt), file) != sizeof(fmt)) {
                return ESP_ERR_INVALID_RESPONSE;
            }
            format = read_le16(fmt);
            info->channels = read_le16(fmt + 2);
            info->sample_rate = read_le32(fmt + 4);
            info->frame_bytes = read_le16(fmt + 12);
            info->bits = read_le16(fmt + 14);
            consumed = sizeof(fmt);
        }
        const uint64_t skip = (uint64_t)chunk_bytes - consumed + (chunk_bytes & 1);
        if (skip > LONG_MAX || fseek(file, (long)skip, SEEK_CUR) != 0) {
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    return ESP_ERR_INVALID_RESPONSE;
}

static int16_t wav_sample(const uint8_t *bytes, size_t bytes_per_sample)
{
    const int playback_divisor = 4;
    if (bytes_per_sample == 1) {
        return ((int32_t)bytes[0] - 128) * 256 / playback_divisor;
    }
    return (int16_t)read_le16(bytes + bytes_per_sample - 2) / playback_divisor;
}

static esp_err_t stream_pcm(FILE *file, const wav_info_t *info)
{
    static uint8_t input[1024];
    static int16_t output[512 * 2];
    const size_t bytes_per_sample = info->bits / 8;
    const size_t frames_per_read = sizeof(input) / info->frame_bytes < 512 ?
                                   sizeof(input) / info->frame_bytes : 512;
    uint32_t remaining = info->data_bytes;
    while (remaining > 0) {
        const size_t available_frames = remaining / info->frame_bytes;
        const size_t frames = available_frames < frames_per_read ? available_frames : frames_per_read;
        const size_t input_bytes = frames * info->frame_bytes;
        if (fread(input, 1, input_bytes, file) != input_bytes) {
            return ESP_ERR_INVALID_SIZE;
        }
        for (size_t frame = 0; frame < frames; ++frame) {
            const uint8_t *source = input + frame * info->frame_bytes;
            output[2 * frame] = wav_sample(source, bytes_per_sample);
            output[2 * frame + 1] = wav_sample(source + (info->channels - 1) * bytes_per_sample,
                                               bytes_per_sample);
        }
        const size_t output_bytes = frames * 2 * sizeof(output[0]);
        size_t written = 0;
        ESP_RETURN_ON_ERROR(i2s_channel_write(tx_chan, output, output_bytes, &written, 1000),
                            AUDIO_TAG, "Write WAV samples");
        if (written != output_bytes) {
            return ESP_ERR_INVALID_SIZE;
        }
        remaining -= input_bytes;
    }
    ESP_LOGI(AUDIO_TAG, "Audio playback completed: %lu PCM bytes", (unsigned long)info->data_bytes);
    return ESP_OK;
}

esp_err_t Audio_play_wav_sd(const char *filename)
{
    if (!filename) {
        return ESP_ERR_INVALID_ARG;
    }
    FILE *file = fopen(filename, "rb");
    if (!file) {
        const int open_error = errno;
        ESP_LOGE(AUDIO_TAG, "Failed to open WAV file %s: %s", filename, strerror(open_error));
        return open_error == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    }

    wav_info_t info = {0};
    esp_err_t err = read_wav_info(file, &info);
    if (err == ESP_OK) {
        ESP_LOGI(AUDIO_TAG, "WAV: %u channels, %lu Hz, %u bits, %lu bytes",
                 info.channels, (unsigned long)info.sample_rate, info.bits,
                 (unsigned long)info.data_bytes);
        if (info.sample_rate < 8000 || info.sample_rate > 48000) {
            err = ESP_ERR_NOT_SUPPORTED;
        } else {
            i2s_std_clk_config_t clock = I2S_STD_CLK_DEFAULT_CONFIG(info.sample_rate);
            err = i2s_channel_disable(tx_chan);
            if (err == ESP_OK) {
                err = i2s_channel_reconfig_std_clock(tx_chan, &clock);
                esp_err_t enable_err = i2s_channel_enable(tx_chan);
                if (err == ESP_OK) err = enable_err;
            }
        }
    }
    if (err == ESP_OK) {
        err = set_Audio_ctrl(true);
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(50));
            err = stream_pcm(file, &info);
            vTaskDelay(pdMS_TO_TICKS((6 * 256 * 1000) / info.sample_rate + 1));
        }
        esp_err_t mute_err = set_Audio_ctrl(false);
        if (err == ESP_OK) err = mute_err;
    }
    fclose(file);
    return err;
}
