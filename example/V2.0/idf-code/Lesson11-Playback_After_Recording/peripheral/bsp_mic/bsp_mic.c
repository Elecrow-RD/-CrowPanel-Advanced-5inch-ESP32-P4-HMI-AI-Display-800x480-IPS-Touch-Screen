/**
 * @file bsp_mic.c
 * @brief Teaching source for 5inch_P4_IDF_11_Playback_After_Recording.
 *
 * This file is part of the CrowPanel Advanced 5-inch ESP32-P4 course.
 * The comments explain module responsibilities and observable behavior
 * without changing the original program logic.
 */

/*————————————————————————————————————————Header file declaration————————————————————————————————————————*/
#include "bsp_mic.h"    // Include the microphone module header file
/*——————————————————————————————————————Header file declaration end——————————————————————————————————————*/

/*——————————————————————————————————————————Variable declaration—————————————————————————————————————————*/
i2s_chan_handle_t rx_chan;    // Global I2S receive channel handle for microphone
/*————————————————————————————————————————Variable declaration end———————————————————————————————————————*/

/*—————————————————————————————————————————Functional function———————————————————————————————————————————*/

esp_err_t mic_init()    // Initialize the microphone I2S channel
{
    esp_err_t err = ESP_OK;    // Initialize error variable

    i2s_chan_config_t rx_chan_cfg = {    // Configure I2S channel parameters
        .id = I2S_NUM_0,                 // Use I2S port 0
        .role = I2S_ROLE_MASTER,         // Set as master
        .dma_desc_num = 6,               // Number of DMA descriptors
        .dma_frame_num = 256,            // Number of frames per DMA descriptor
        .auto_clear_after_cb = true,     // Auto-clear DMA after callback
        .auto_clear_before_cb = true,    // Auto-clear DMA before callback
        .allow_pd = false,               // Disallow power-down mode
        .intr_priority = 0,              // Interrupt priority
    };
    err = i2s_new_channel(&rx_chan_cfg, NULL, &rx_chan);    // Create I2S receive channel
    if (err != ESP_OK)
        return err;    // Return if failed

    i2s_pdm_rx_config_t pdm_rx_cfg = {    // Configure PDM receive parameters
        .clk_cfg = {                       // Clock configuration
            .sample_rate_hz = MIC_SAMPLE_RATE,    // Set sample rate 16kHz
            .clk_src = I2S_CLK_SRC_DEFAULT,       // Use default clock source
            .mclk_multiple = I2S_MCLK_MULTIPLE_256, // MCLK multiplier
            .dn_sample_mode = I2S_PDM_DSR_8S,       // Downsample mode
            .bclk_div = 8,                           // Bit clock divider
        },
        /* The data bit-width of PDM mode is fixed to 16 */
        .slot_cfg = {                   // Slot configuration
            .data_bit_width = I2S_DATA_BIT_WIDTH_16BIT,    // 16-bit data width
            .slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO,     // Slot bit width auto
            .slot_mode = I2S_SLOT_MODE_MONO,              // Mono mode
            .slot_mask = I2S_PDM_SLOT_LEFT,              // Left channel used
            .hp_en = true,                               // Enable high-pass filter
            .hp_cut_off_freq_hz = 35.5,                  // High-pass cutoff frequency
            .amplify_num = 1,                            // Amplification factor
        },
        .gpio_cfg = {                   // GPIO configuration
            .clk = MIC_GPIO_CLK,        // Clock pin
            .din = MIC_GPIO_SDIN2,      // Data input pin
            .invert_flags = {
                .clk_inv = false,      // Clock polarity not inverted
            },
        },
    };
    err = i2s_channel_init_pdm_rx_mode(rx_chan, &pdm_rx_cfg);    // Initialize PDM RX mode
    if (err != ESP_OK)
        return err;    // Return if failed
    err = i2s_channel_enable(rx_chan);    // Enable the RX channel
    if (err != ESP_OK)
        return err;    // Return if failed
    return err;    // Return success
}

esp_err_t mic_read_to_audio(size_t rec_seconds)    // Record audio from microphone and play
{
    esp_err_t err = ESP_OK;     // Initialize error variable
    size_t bytes_read = 0;      // Bytes read from microphone
    size_t bytes_write = 0;     // Bytes written to audio output

    if (rec_seconds > 60)    // Check maximum recording duration
    {
        MIC_INFO("Exceeding the maximum recording duration");    // Log warning
        return ESP_FAIL;    // Return failure
    }

    size_t rec_size = rec_seconds * BYTE_RATE;    // Calculate total bytes to record
    i2s_chan_handle_t write_handle = get_audio_handle();    // Get audio output channel handle

    int16_t *read_buf = heap_caps_malloc(rec_size, MALLOC_CAP_SPIRAM);    // Allocate buffer for recording
    if (NULL == read_buf) {
        MIC_INFO("mic read_buf fail to apply");    // Log allocation failure
        return ESP_FAIL;    // Return failure
    }
    MIC_INFO("Recording %u seconds", (unsigned)rec_seconds);
    err = i2s_channel_read(rx_chan, read_buf, rec_size, &bytes_read, portMAX_DELAY);
    if (err == ESP_OK && bytes_read != rec_size) err = ESP_ERR_INVALID_SIZE;
    if (err != ESP_OK) {
        heap_caps_free(read_buf);
        return err;
    }

    int16_t minimum = INT16_MAX;
    int16_t maximum = INT16_MIN;
    const size_t sample_count = bytes_read / sizeof(*read_buf);
    for (size_t sample = 0; sample < sample_count; ++sample) {
        if (read_buf[sample] < minimum) minimum = read_buf[sample];
        if (read_buf[sample] > maximum) maximum = read_buf[sample];
    }
    const int32_t peak = maximum > -(int32_t)minimum ? maximum : -(int32_t)minimum;
    const int32_t playback_peak = INT16_MAX * 3 / 8;
    const int32_t max_gain = 6;
    const int32_t minimum_denominator = (playback_peak + max_gain - 1) / max_gain;
    const int32_t scale_denominator = peak > minimum_denominator ? peak : minimum_denominator;
    MIC_INFO("Captured %u samples, min %d, max %d; starting playback",
             (unsigned)sample_count, minimum, maximum);

    int16_t stereo[256 * 2];
    err = set_Audio_ctrl(true);
    if (err == ESP_OK) vTaskDelay(pdMS_TO_TICKS(50));
    for (size_t offset = 0; err == ESP_OK && offset < sample_count; offset += 256) {
        size_t frames = sample_count - offset;
        if (frames > 256) frames = 256;
        for (size_t frame = 0; frame < frames; ++frame) {
            int32_t value = (int32_t)read_buf[offset + frame] * playback_peak / scale_denominator;
            stereo[frame * 2] = (int16_t)value;
            stereo[frame * 2 + 1] = (int16_t)value;
        }
        size_t bytes = frames * 2 * sizeof(stereo[0]);
        err = i2s_channel_write(write_handle, stereo, bytes, &bytes_write, 1000);
        if (err == ESP_OK && bytes_write != bytes) err = ESP_ERR_INVALID_SIZE;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_err_t mute_err = set_Audio_ctrl(false);
    heap_caps_free(read_buf);
    return err == ESP_OK ? mute_err : err;
}
/*———————————————————————————————————————Functional function end—————————————————————————————————————————*/
