/**
 * @file main.c
 * @brief Teaching source for 5inch_P4_IDF_13_Camera_Real_Time.
 *
 * This file is part of the CrowPanel Advanced 5-inch ESP32-P4 course.
 * The comments explain module responsibilities and observable behavior
 * without changing the original program logic.
 */

/*————————————————————————————————————————Header file declaration————————————————————————————————————————*/
#include "main.h"   // Include the main header file containing necessary definitions and declarations
/*——————————————————————————————————————Header file declaration end——————————————————————————————————————*/

/*——————————————————————————————————————————Variable declaration—————————————————————————————————————————*/
// function declaration
void init_fail(const char *name, esp_err_t err);   // Function declaration for initialization failure handling
void Init(void);   // Function declaration for system initialization
/*————————————————————————————————————————Variable declaration end———————————————————————————————————————*/

/*—————————————————————————————————————————Functional function———————————————————————————————————————————*/
void init_fail(const char *name, esp_err_t err)   // Function to handle initialization failures
{
    static bool state = false;   // Flag to avoid repeated error logging
    while (1)   // Stay in infinite loop after failure
    {
        if (!state)   // Print error message only once
        {
            MAIN_ERROR("%s init  [ %s ]", name, esp_err_to_name(err));   // Log initialization failure with error name
            state = true;   // Update state to prevent repeated logs
        }
        vTaskDelay(1000 / portTICK_PERIOD_MS);   // Wait 1 second before looping again
    }
}

void Init(void)   // System initialization function
{
    static esp_err_t err = ESP_OK;   // Variable to store function return values

    static esp_ldo_channel_handle_t phy_power;
    static esp_ldo_channel_handle_t io_power;
    const esp_ldo_channel_config_t phy_config = { .chan_id = 3, .voltage_mv = 2500 };
    const esp_ldo_channel_config_t io_config = { .chan_id = 4, .voltage_mv = 3300 };
    err = esp_ldo_acquire_channel(&phy_config, &phy_power);
    if (err != ESP_OK) init_fail("camera PHY supply", err);
    err = esp_ldo_acquire_channel(&io_config, &io_power);
    if (err != ESP_OK) init_fail("board I/O supply", err);

    err = i2c_init();
    if (err != ESP_OK)
        init_fail("i2c", err);
    vTaskDelay(200 / portTICK_PERIOD_MS);

    err = stc8_i2c_init();
    if (err != ESP_OK)
        init_fail("stc8h1kxx", err);

    MAIN_INFO("I2C and stc8 init success");  // Print success log

    err = stc8_gpio_set_level(STC8_GPIO_OUT_CSI_RST, 0);
    if (err != ESP_OK) init_fail("camera reset", err);
    vTaskDelay(pdMS_TO_TICKS(10));
    err = stc8_gpio_set_level(STC8_GPIO_OUT_CSI_RST, 1);
    if (err != ESP_OK) init_fail("camera reset release", err);
    vTaskDelay(pdMS_TO_TICKS(30));

    err = set_lcd_blight(100);  // Enable backlight with 100% brightness
    if (err != ESP_OK) {  // Check error
        init_fail("LCD Backlight", err);  // Handle failure
    }
    MAIN_INFO("LCD backlight opened (brightness: 100)");  // Log success message for backlight

    err = display_init();   // Initialize LCD display
    if (err != ESP_OK)   // Check for error
        init_fail("display", err);   // Handle initialization failure

    err = camera_video_init();   // Initialize camera module
    if (err != ESP_OK)   // Check for error
        init_fail("camera", err);   // Handle initialization failure
    int video_node = camera_work();
    if (video_node == -1)
        init_fail("camera", ESP_FAIL);
}

void app_main(void)   // Main application entry point
{
    MAIN_INFO("----------Camera task----------\r\n");   // Print start log message

    Init();   // Call system initialization function

    if (lvgl_port_lock(0))
    {
        set_camera_img_display(true);
        lvgl_port_unlock();
    }
}
/*———————————————————————————————————————Functional function end—————————————————————————————————————————*/
