/**
 * @file bsp_camera.c
 * @brief Teaching source for 5inch_P4_IDF_13_Camera_Real_Time.
 *
 * This file is part of the CrowPanel Advanced 5-inch ESP32-P4 course.
 * The comments explain module responsibilities and observable behavior
 * without changing the original program logic.
 */

/*————————————————————————————————————————Header file declaration————————————————————————————————————————*/
#include "bsp_camera.h"
/*——————————————————————————————————————Header file declaration end——————————————————————————————————————*/

/*——————————————————————————————————————————Variable declaration—————————————————————————————————————————*/
static i2c_master_bus_handle_t sccb_bus_handle = NULL;
static lv_obj_t *camera_obj;
static camera_video_t camera_video;
uint8_t *cam_buffer[2];
size_t cam_buffer_size[2];
static uint8_t *display_buffer;
static size_t camera_stride;
static size_t camera_frame_size;
int camera_video_id = 0;

#define CAMERA_DISPLAY_WIDTH  H_size
#define CAMERA_DISPLAY_HEIGHT V_size
#define CAMERA_BYTES_PER_PIXEL ((BITS_PER_PIXEL + 7) / 8)
/*————————————————————————————————————————Variable declaration end———————————————————————————————————————*/

/*—————————————————————————————————————————Functional function———————————————————————————————————————————*/

esp_err_t camera_video_init()
{
    esp_err_t err = ESP_OK;
    i2c_master_bus_config_t sccb_conf = {
        .i2c_port = SCCB_MASTER_PORT,
        .sda_io_num = SCCB_GPIO_SDA,
        .scl_io_num = SCCB_GPIO_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .flags.enable_internal_pullup = true,
    };
    CAMERA_INFO("Initializing SCCB Bus.......");
    err = i2c_new_master_bus(&sccb_conf, &sccb_bus_handle);
    if (err != ESP_OK) return err;
    err = i2c_master_probe(sccb_bus_handle, 0x30, 100);
    if (err != ESP_OK) {
        CAMERA_ERROR("SC2336 did not respond at SCCB address 0x30: %s", esp_err_to_name(err));
        return err;
    }
    esp_video_init_csi_config_t csi_config = {
        .dont_init_ldo = true,
        .sccb_config = {
            .init_sccb = true,
            .i2c_config = {
                .port = SCCB_MASTER_PORT,
                .scl_pin = SCCB_GPIO_SCL,
                .sda_pin = SCCB_GPIO_SDA,
            },
            .freq = 100000,
        },
        .reset_pin = -1,
        .pwdn_pin = -1,
    };
    csi_config.sccb_config.init_sccb = false;
    csi_config.sccb_config.i2c_handle = sccb_bus_handle;
    esp_video_init_config_t cam_config_ptr = {
        .csi = &csi_config,
    };
    err = esp_video_init(&cam_config_ptr);
    if (err != ESP_OK)
        return err;
    return err;
}

/**
 * @brief Perform the video open operation.
 *
 * Called by the application when this module operation is required.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
int video_open()
{
    struct v4l2_format camera_format;
    struct v4l2_capability capability;
#if CONFIG_ENABLE_CAM_SENSOR_PIC_VFLIP || CONFIG_ENABLE_CAM_SENSOR_PIC_HFLIP
    struct v4l2_ext_controls controls;
    struct v4l2_ext_control control[1];
#endif
    /* The ISP controller is attached to the CSI capture device.  /dev/video20
     * is metadata/statistics capture only and cannot provide image frames. */
    int fd = open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME, O_RDONLY | O_NONBLOCK, 0);
    if (fd < 0)
    {
        CAMERA_ERROR("Open video failed");
        return -1;
    }
    if (ioctl(fd, VIDIOC_QUERYCAP, &capability))
    {
        CAMERA_ERROR("failed to get capability");
        goto exit_0;
    }
    CAMERA_INFO("version: %d.%d.%d", (uint16_t)(capability.version >> 16), (uint8_t)(capability.version >> 8), (uint8_t)capability.version);
    CAMERA_INFO("driver:  %s", capability.driver);
    CAMERA_INFO("card:    %s", capability.card);
    CAMERA_INFO("bus:     %s", capability.bus_info);
    memset(&camera_format, 0, sizeof(camera_format));
    camera_format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(fd, VIDIOC_G_FMT, &camera_format) != 0)
    {
        CAMERA_ERROR("failed to get format");
        goto exit_0;
    }
    if (camera_format.fmt.pix.pixelformat != V4L2_PIX_FMT_RGB565)
    {
        struct v4l2_format format = {
            .type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
            .fmt.pix.width = camera_format.fmt.pix.width,
            .fmt.pix.height = camera_format.fmt.pix.height,
            .fmt.pix.pixelformat = V4L2_PIX_FMT_RGB565,
        };
        if (ioctl(fd, VIDIOC_S_FMT, &format) != 0)
        {
            CAMERA_ERROR("failed to set format");
            goto exit_0;
        }
    }
    CAMERA_INFO("format: %u x %u", (unsigned)camera_format.fmt.pix.width,
                (unsigned)camera_format.fmt.pix.height);
    camera_video.camera_buf_hes = camera_format.fmt.pix.width;
    camera_video.camera_buf_ves = camera_format.fmt.pix.height;
    /* CSI RGB565 buffers are tightly packed in this driver.  Do not use the
     * unreliable bytesperline/sizeimage values returned by IDF 5.5.x here. */
    camera_stride = camera_video.camera_buf_hes * CAMERA_BYTES_PER_PIXEL;
    camera_frame_size = camera_stride * camera_video.camera_buf_ves;
    CAMERA_INFO("app_video_open successful");
#if CONFIG_ENABLE_CAM_SENSOR_PIC_VFLIP
    controls.ctrl_class = V4L2_CTRL_CLASS_USER;
    controls.count = 1;
    controls.controls = control;
    control[0].id = V4L2_CID_VFLIP;
    control[0].value = 1;
    if (ioctl(fd, VIDIOC_S_EXT_CTRLS, &controls) != 0)
    {
        CAMERA_ERROR("failed to mirror the frame horizontally and skip this step");
    }
#endif
#if CONFIG_ENABLE_CAM_SENSOR_PIC_HFLIP
    controls.ctrl_class = V4L2_CTRL_CLASS_USER;
    controls.count = 1;
    controls.controls = control;
    control[0].id = V4L2_CID_HFLIP;
    control[0].value = 1;
    if (ioctl(fd, VIDIOC_S_EXT_CTRLS, &controls) != 0)
    {
        CAMERA_ERROR("failed to mirror the frame horizontally and skip this step");
    }
#endif
    CAMERA_INFO("fd = %d", fd);
    return fd;
exit_0:
    close(fd);
    return -1;
}

/**
 * @brief Perform the camera video set bufs operation.
 *
 * Called by the application when this module operation is required.
 * @param video_fd Input or output value used by this operation.
 * @param fb_num Input or output value used by this operation.
 * @param fb Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t camera_video_set_bufs(int video_fd, uint32_t fb_num, const void **fb)
{
    struct v4l2_requestbuffers req;
    if (fb_num > MAX_BUFFER_COUNT)
    {
        CAMERA_ERROR("buffer num is too large");
        return ESP_FAIL;
    }
    else if (fb_num < 2)
    {
        CAMERA_ERROR("At least two buffers are required");
        return ESP_FAIL;
    }
    memset(&req, 0, sizeof(req));
    req.count = fb_num;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    camera_video.camera_mem_mode = req.memory = fb ? V4L2_MEMORY_USERPTR : V4L2_MEMORY_MMAP;
    if (ioctl(video_fd, VIDIOC_REQBUFS, &req) != 0)
    {
        CAMERA_ERROR("req bufs failed");
        goto errout_req_bufs;
    }
    for (int i = 0; i < fb_num; i++)
    {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = req.memory;
        buf.index = i;
        if (ioctl(video_fd, VIDIOC_QUERYBUF, &buf) != 0)
        {
            CAMERA_ERROR("query buf failed");
            goto errout_req_bufs;
        }
        if (req.memory == V4L2_MEMORY_MMAP)
        {
            camera_video.camera_buffer[i] = mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, video_fd, buf.m.offset);
            if (camera_video.camera_buffer[i] == NULL)
            {
                CAMERA_ERROR("mmap failed");
                goto errout_req_bufs;
            }
        }
        else
        {
            if (!fb[i])
            {
                CAMERA_ERROR("frame buffer is NULL");
                goto errout_req_bufs;
            }
            buf.m.userptr = (unsigned long)fb[i];
            camera_video.camera_buffer[i] = (uint8_t *)fb[i];
        }
        camera_video.camera_buf_size = buf.length;
        if (ioctl(video_fd, VIDIOC_QBUF, &buf) != 0)
        {
            CAMERA_ERROR("queue frame buffer failed");
            goto errout_req_bufs;
        }
    }
    return ESP_OK;
errout_req_bufs:
    close(video_fd);
    return ESP_FAIL;
}

/**
 * @brief Perform the camera video get bufs operation.
 *
 * Called by the application when this module operation is required.
 * @param fb_num Input or output value used by this operation.
 * @param fb Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t camera_video_get_bufs(int fb_num, void **fb)
{
    if (fb_num > MAX_BUFFER_COUNT)
    {
        CAMERA_ERROR("buffer num is too large");
        return ESP_FAIL;
    }
    else if (fb_num < 2)
    {
        CAMERA_ERROR("At least two buffers are required");
        return ESP_FAIL;
    }
    for (int i = 0; i < fb_num; i++)
    {
        if (camera_video.camera_buffer[i] != NULL)
        {
            fb[i] = camera_video.camera_buffer[i];
        }
        else
        {
            CAMERA_ERROR("frame buffer is NULL");
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

/**
 * @brief Perform the app video get buf size operation.
 *
 * Called by the application when this module operation is required.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
uint32_t app_video_get_buf_size(void)
{
    return camera_frame_size ? (uint32_t)camera_frame_size : camera_video.camera_buf_hes * camera_video.camera_buf_ves * 2;
}

/**
 * @brief Perform the video receive video frame operation.
 *
 * Called by the application when this module operation is required.
 * @param video_fd Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
static inline esp_err_t video_receive_video_frame(int video_fd)
{
    memset(&camera_video.v4l2_buf, 0, sizeof(camera_video.v4l2_buf));
    camera_video.v4l2_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    camera_video.v4l2_buf.memory = camera_video.camera_mem_mode;
    int res = ioctl(video_fd, VIDIOC_DQBUF, &(camera_video.v4l2_buf));
    if (res != 0)
    {
        CAMERA_ERROR("failed to receive video frame");
        return ESP_FAIL;
    }
    return ESP_OK;
}

/**
 * @brief Perform the video operation video frame operation.
 *
 * Called by the application when this module operation is required.
 * @param video_fd Input or output value used by this operation.
 * @return None.
 */
static inline void video_operation_video_frame(int video_fd)
{
    camera_video.v4l2_buf.m.userptr = (unsigned long)camera_video.camera_buffer[camera_video.v4l2_buf.index];
    camera_video.v4l2_buf.length = camera_video.camera_buf_size;
    uint8_t buf_index = camera_video.v4l2_buf.index;
    camera_video.user_camera_video_frame_operation_cb(
        camera_video.camera_buffer[buf_index],
        buf_index,
        camera_video.camera_buf_hes,
        camera_video.camera_buf_ves,
        camera_video.camera_buf_size);
}

/**
 * @brief Perform the video free video frame operation.
 *
 * Called by the application when this module operation is required.
 * @param video_fd Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
static inline esp_err_t video_free_video_frame(int video_fd)
{
    if (ioctl(video_fd, VIDIOC_QBUF, &(camera_video.v4l2_buf)) != 0)
    {
        CAMERA_ERROR("failed to free video frame");
        return ESP_FAIL;
    }
    return ESP_OK;
}

/**
 * @brief Perform the video stream start operation.
 *
 * Called by the application when this module operation is required.
 * @param video_fd Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
static inline esp_err_t video_stream_start(int video_fd)
{
    CAMERA_INFO("Video Stream Start");
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(video_fd, VIDIOC_STREAMON, &type))
    {
        CAMERA_ERROR("failed to start stream");
        return ESP_FAIL;
    }
    struct v4l2_format format = {0};
    format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(video_fd, VIDIOC_G_FMT, &format) != 0)
    {
        CAMERA_ERROR("get fmt failed");
        return ESP_FAIL;
    }
    return ESP_OK;
}

/**
 * @brief Perform the video stream stop operation.
 *
 * Called when the application releases or stops the related resource.
 * @param video_fd Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
static inline esp_err_t video_stream_stop(int video_fd)
{
    CAMERA_INFO("Video Stream Stop");
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(video_fd, VIDIOC_STREAMOFF, &type))
    {
        CAMERA_ERROR("failed to stop stream");
        return ESP_FAIL;
    }
    xEventGroupSetBits(camera_video.video_event_group, VIDEO_TASK_DELETE_DONE);
    return ESP_OK;
}

/**
 * @brief Perform the video stream task operation.
 *
 * Called by the FreeRTOS scheduler after the task is created.
 * @param arg Input or output value used by this operation.
 * @return None.
 */
static void video_stream_task(void *arg)
{
    int video_fd = (int)(intptr_t)arg;
    esp_err_t err = ESP_OK;
    while (1)
    {
        EventBits_t bits = xEventGroupGetBits(camera_video.video_event_group);
        if (bits & VIDEO_TASK_DELETE)
        {
            xEventGroupClearBits(camera_video.video_event_group, VIDEO_TASK_DELETE);
            CAMERA_INFO("stop stream");
            err = video_stream_stop(video_fd);
            if (err != ESP_OK)
            {
                CAMERA_ERROR("stop stream: [ %s ]", esp_err_to_name(err));
            }
            break;
        }
        if (bits & VIDEO_TASK_DISPLAY_EN)
        {
            err = video_receive_video_frame(video_fd);
            if (err != ESP_OK)
            {
                CAMERA_ERROR("receive video frame: [ %s ]", esp_err_to_name(err));
                vTaskDelay(pdMS_TO_TICKS(5));
                continue;
            }
            video_operation_video_frame(video_fd);
            err = video_free_video_frame(video_fd);
            if (err != ESP_OK)
            {
                CAMERA_ERROR("free video frame: [ %s ]", esp_err_to_name(err));
            }
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(33));
        }
    }
    vTaskDelete(NULL);
}

/**
 * @brief Perform the video stream task start operation.
 *
 * Called by the FreeRTOS scheduler after the task is created.
 * @param video_fd Input or output value used by this operation.
 * @param core_id Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t video_stream_task_start(int video_fd, int core_id)
{
    if (camera_video.video_event_group == NULL)
    {
        camera_video.video_event_group = xEventGroupCreate();
        if (camera_video.video_event_group == NULL)
            return ESP_ERR_NO_MEM;
    }
    xEventGroupClearBits(camera_video.video_event_group, VIDEO_TASK_DELETE_DONE | VIDEO_TASK_DISPLAY_EN);
    esp_err_t err = video_stream_start(video_fd);
    if (err != ESP_OK)
        return err;
    BaseType_t result = xTaskCreatePinnedToCore(video_stream_task, "video stream task", 4096,
                                               (void *)(intptr_t)video_fd, 3,
                                               &camera_video.video_stream_task_handle, core_id);
    if (result != pdPASS)
    {
        CAMERA_ERROR("failed to create video stream task");
        goto errout;
    }
    return ESP_OK;
errout:
    video_stream_stop(video_fd);
    return ESP_FAIL;
}

/**
 * @brief Perform the video stream task stop operation.
 *
 * Called by the FreeRTOS scheduler after the task is created.
 * @param video_fd Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t video_stream_task_stop(int video_fd)
{
    xEventGroupSetBits(camera_video.video_event_group, VIDEO_TASK_DELETE);
    return ESP_OK;
}

/**
 * @brief Perform the video register frame operation cb operation.
 *
 * Called by the application when this module operation is required.
 * @param operation_cb Input or output value used by this operation.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t video_register_frame_operation_cb(camera_video_frame_operation_cb_t operation_cb)
{
    camera_video.user_camera_video_frame_operation_cb = operation_cb;
    return ESP_OK;
}

/**
 * @brief Perform the video stream wait stop operation.
 *
 * Called when the application releases or stops the related resource.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
esp_err_t video_stream_wait_stop(void)
{
    xEventGroupWaitBits(camera_video.video_event_group, VIDEO_TASK_DELETE_DONE, pdTRUE, pdTRUE, portMAX_DELAY);
    CAMERA_INFO("Video Stream Task Stopped Done");
    return ESP_OK;
}

/**
 * @brief Perform the camera video frame operation operation.
 *
 * Called by the application when this module operation is required.
 * @param camera_buf Input or output value used by this operation.
 * @param camera_buf_index Input or output value used by this operation.
 * @param camera_buf_hes Input or output value used by this operation.
 * @param camera_buf_ves Input or output value used by this operation.
 * @param camera_buf_len Input or output value used by this operation.
 * @return None.
 */
static void camera_video_frame_operation(uint8_t *camera_buf, uint8_t camera_buf_index, uint32_t camera_buf_hes, uint32_t camera_buf_ves, size_t camera_buf_len)
{
    EventBits_t bits = xEventGroupGetBits(camera_video.video_event_group);
    if (!(bits & VIDEO_TASK_DISPLAY_EN))
        return;
    if (display_buffer == NULL || camera_buf_hes < CAMERA_DISPLAY_WIDTH || camera_buf_ves < CAMERA_DISPLAY_HEIGHT)
        return;
    if (lvgl_port_lock(100))
    {
        const size_t src_stride = camera_stride ? camera_stride : camera_buf_hes * CAMERA_BYTES_PER_PIXEL;
        const size_t dst_stride = CAMERA_DISPLAY_WIDTH * CAMERA_BYTES_PER_PIXEL;
        const uint32_t crop_x = (camera_buf_hes - CAMERA_DISPLAY_WIDTH) / 2;
        const uint32_t crop_y = (camera_buf_ves - CAMERA_DISPLAY_HEIGHT) / 2;
        const uint8_t *src = camera_buf + crop_y * src_stride + crop_x * CAMERA_BYTES_PER_PIXEL;

        for (uint32_t y = 0; y < CAMERA_DISPLAY_HEIGHT; y++)
        {
            const uint8_t *src_row = src + y * src_stride;
            uint8_t *dst_row = display_buffer + y * dst_stride;
            /* IDF 5.5.x CSI delivers RGB565 high-byte first, while LVGL's
             * RGB565 buffer is little-endian.  Swap each pixel explicitly. */
            for (size_t x = 0; x < dst_stride; x += 2) {
                dst_row[x] = src_row[x + 1];
                dst_row[x + 1] = src_row[x];
            }
        }
        lv_obj_invalidate(camera_obj);
        lv_refr_now(NULL);
        static unsigned displayed_frames;
        ++displayed_frames;
        if (displayed_frames == 1) {
            CAMERA_INFO("First camera frame: %lu x %lu", (unsigned long)camera_buf_hes, (unsigned long)camera_buf_ves);
        } else if (displayed_frames == 120) {
            CAMERA_INFO("Displayed 120 camera frames");
        }
        lvgl_port_unlock();
    }
}

/**
 * @brief Perform the camera work operation.
 *
 * Called by the application when this module operation is required.
 * @return Result produced by the operation; see the function implementation for success and error values.
 */
int camera_work()
{
    esp_err_t err = ESP_OK;
    size_t cache_line_size = 0;
    camera_video_id = video_open();
    if (camera_video_id < 0)
    {
        CAMERA_ERROR("failed to open camera video device");
        return -1;
    }
    CAMERA_INFO("camera_video_id = %d", camera_video_id);
    const size_t frame_buffer_size = app_video_get_buf_size();
    const size_t display_buffer_size = CAMERA_DISPLAY_WIDTH * CAMERA_DISPLAY_HEIGHT * CAMERA_BYTES_PER_PIXEL;
    err = esp_cache_get_alignment(MALLOC_CAP_SPIRAM, &cache_line_size);
    if (err != ESP_OK || cache_line_size == 0)
    {
        CAMERA_ERROR("failed to get PSRAM cache alignment: %s", esp_err_to_name(err));
        close(camera_video_id);
        return -1;
    }
    for (int i = 0; i < 2; i++)
    {
        cam_buffer[i] = (uint8_t *)heap_caps_aligned_alloc(cache_line_size, frame_buffer_size, MALLOC_CAP_SPIRAM);
        if (cam_buffer[i] == NULL)
        {
            CAMERA_ERROR("failed to allocate camera frame buffer %d (%u bytes)", i, (unsigned)frame_buffer_size);
            for (int j = 0; j < i; j++)
            {
                heap_caps_free(cam_buffer[j]);
                cam_buffer[j] = NULL;
            }
            close(camera_video_id);
            return -1;
        }
        cam_buffer_size[i] = frame_buffer_size;
    }
    display_buffer = (uint8_t *)heap_caps_aligned_alloc(cache_line_size, display_buffer_size, MALLOC_CAP_SPIRAM);
    if (display_buffer == NULL)
    {
        CAMERA_ERROR("failed to allocate display buffer (%u bytes)", (unsigned)display_buffer_size);
        for (int i = 0; i < 2; i++)
        {
            heap_caps_free(cam_buffer[i]);
            cam_buffer[i] = NULL;
        }
        close(camera_video_id);
        return -1;
    }
    CAMERA_INFO("allocated 2 camera buffers (%u bytes each) and display buffer (%u bytes)",
                (unsigned)frame_buffer_size, (unsigned)display_buffer_size);
    err = video_register_frame_operation_cb(camera_video_frame_operation);
    if (err != ESP_OK)
    {
        CAMERA_INFO("register frame operation ERROR");
    }
    if (lvgl_port_lock(0))
    {
        camera_obj = lv_canvas_create(lv_screen_active());
        lv_obj_set_size(camera_obj, CAMERA_DISPLAY_WIDTH, CAMERA_DISPLAY_HEIGHT);
        memset(display_buffer, 0xFF, display_buffer_size);
        lv_canvas_set_buffer(camera_obj, display_buffer, CAMERA_DISPLAY_WIDTH, CAMERA_DISPLAY_HEIGHT, LV_COLOR_FORMAT_RGB565);
        lv_obj_align(camera_obj, LV_ALIGN_CENTER, 0, 0);
        lv_obj_clear_flag(lv_screen_active(), LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(camera_obj, LV_OBJ_FLAG_HIDDEN);
        lvgl_port_unlock();
    }
    err = camera_video_set_bufs(camera_video_id, 2, (const void **)cam_buffer);
    if (err != ESP_OK)
    {
        CAMERA_ERROR("failed to configure camera frame buffers: %s", esp_err_to_name(err));
    } else {
        err = video_stream_task_start(camera_video_id, 0);
        if (err != ESP_OK)
            CAMERA_ERROR("failed to start camera stream task: %s", esp_err_to_name(err));
    }
    if (err == ESP_OK)
        return camera_video_id;

    close(camera_video_id);
    camera_video_id = -1;
    if (camera_obj && lvgl_port_lock(0)) {
        lv_obj_delete(camera_obj);
        camera_obj = NULL;
        lvgl_port_unlock();
    }
    heap_caps_free(display_buffer);
    display_buffer = NULL;
    for (int index = 0; index < 2; ++index) {
        heap_caps_free(cam_buffer[index]);
        cam_buffer[index] = NULL;
    }
    return -1;
}

/**
 * @brief Perform the set camera img display operation.
 *
 * Called by the application when this module operation is required.
 * @param state Input or output value used by this operation.
 * @return None.
 */
void set_camera_img_display(bool state)
{
    if (state)
    {
        if (camera_obj != NULL)
            lv_obj_clear_flag(camera_obj, LV_OBJ_FLAG_HIDDEN);

        if (camera_video.video_event_group)
            xEventGroupSetBits(camera_video.video_event_group, VIDEO_TASK_DISPLAY_EN);
    }
    else
    {
        if (camera_obj != NULL)
            lv_obj_add_flag(camera_obj, LV_OBJ_FLAG_HIDDEN);

        if (camera_video.video_event_group)
            xEventGroupClearBits(camera_video.video_event_group, VIDEO_TASK_DISPLAY_EN);
    }
}
/*———————————————————————————————————————Functional function end—————————————————————————————————————————*/
