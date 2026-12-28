from machine import Pin
from i2c import I2C
import time
import lvgl as lv
import lcd_bus

# Import your peripheral driver modules
import gt911
from gt911 import GT911
from rgb_display import RGBDisplay
from stc8h1kxx import STC8H1KXX
from dht20 import DHT20

# --------------------------
# Hardware Parameter Configuration
# --------------------------
LCD_WIDTH = 800
LCD_HEIGHT = 480

I2C_BUS = 0
I2C_SDA_PIN = 45
I2C_SCL_PIN = 46
I2C_FREQ = 400_000

TOUCH_RST_PIN = 36
TOUCH_INT_PIN = 42
GT911_COMMAND_REGISTER = 0x8040
GT911_COORDINATE_MODE = b"\x00"

# RGB Screen Timing Configuration
RGB_LCD_PIXEL_CLOCK_HZ    = (18_000_000) # Usually write as 18000000 is fine
RGB_LCD_HSYNC             = 4
RGB_LCD_HBP               = 8
RGB_LCD_HFP               = 8
RGB_LCD_VSYNC             = 4
RGB_LCD_VBP               = 16
RGB_LCD_VFP               = 16

# RGB Screen Pin Configuration
RGB_PIN_NUM_HSYNC         = 40
RGB_PIN_NUM_VSYNC         = 41
RGB_PIN_NUM_DE            = 2
RGB_PIN_NUM_PCLK          = 3

# 16-bit RGB565 data pins
RGB_PIN_NUM_DATA0         = 8
RGB_PIN_NUM_DATA1         = 7
RGB_PIN_NUM_DATA2         = 6
RGB_PIN_NUM_DATA3         = 5
RGB_PIN_NUM_DATA4         = 4
RGB_PIN_NUM_DATA5         = 14
RGB_PIN_NUM_DATA6         = 13
RGB_PIN_NUM_DATA7         = 12
RGB_PIN_NUM_DATA8         = 11
RGB_PIN_NUM_DATA9         = 10
RGB_PIN_NUM_DATA10        = 9
RGB_PIN_NUM_DATA11        = 19
RGB_PIN_NUM_DATA12        = 18
RGB_PIN_NUM_DATA13        = 17
RGB_PIN_NUM_DATA14        = 16
RGB_PIN_NUM_DATA15        = 15

LED = Pin(48, Pin.OUT, value=0)

def device_init():
    print("Initializing peripherals...")
    
    # 1. Initialize LVGL
    if not lv.is_initialized():
        lv.init()
    
    # 2. Initialize I2C bus (for STC8 controller, GT911 touch, DHT20 temperature/humidity sensor)
    i2c_bus = I2C.Bus(
        host = I2C_BUS, 
        sda=I2C_SDA_PIN, 
        scl=I2C_SCL_PIN, 
        freq=I2C_FREQ
    )
    print(f"\n📡 Scanning I2C bus devices: {[hex(d) for d in i2c_bus.scan()]}")
    
    i2c_stc8 = I2C.Device(
        bus = i2c_bus, 
        dev_id = STC8H1KXX.I2C_ADDR, 
        reg_bits=8
    )
    stc8 = STC8H1KXX(i2c_stc8)
    stc8.set_pwm_duty(STC8H1KXX.PWM_LCD_BL_EN, 0)
    stc8.set_gpio_level(STC8H1KXX.GPIO_OUT_LCD_BL_POWER, 1)

    # 4. Initialize underlying RGB bus (lcd_bus.RGBBus)
    # Modify parameter names according to your lcd_bus.pyi file definition
    print("Configuring RGB bus...")
    rgb_bus = lcd_bus.RGBBus(
        hsync=RGB_PIN_NUM_HSYNC,
        vsync=RGB_PIN_NUM_VSYNC,
        de=RGB_PIN_NUM_DE,
        pclk=RGB_PIN_NUM_PCLK,
        data0=RGB_PIN_NUM_DATA0,
        data1=RGB_PIN_NUM_DATA1,
        data2=RGB_PIN_NUM_DATA2,
        data3=RGB_PIN_NUM_DATA3,
        data4=RGB_PIN_NUM_DATA4,
        data5=RGB_PIN_NUM_DATA5,
        data6=RGB_PIN_NUM_DATA6,
        data7=RGB_PIN_NUM_DATA7,
        data8=RGB_PIN_NUM_DATA8,
        data9=RGB_PIN_NUM_DATA9,
        data10=RGB_PIN_NUM_DATA10,
        data11=RGB_PIN_NUM_DATA11,
        data12=RGB_PIN_NUM_DATA12,
        data13=RGB_PIN_NUM_DATA13,
        data14=RGB_PIN_NUM_DATA14,
        data15=RGB_PIN_NUM_DATA15,
        freq=RGB_LCD_PIXEL_CLOCK_HZ,
        hsync_pulse_width=RGB_LCD_HSYNC,
        hsync_back_porch=RGB_LCD_HBP,
        hsync_front_porch=RGB_LCD_HFP,
        vsync_pulse_width=RGB_LCD_VSYNC,
        vsync_back_porch=RGB_LCD_VBP,
        vsync_front_porch=RGB_LCD_VFP,
        pclk_active_low=True,
        pclk_idle_high=True,
    )

    # 5. Instantiate RGBDisplay driver and mount to LVGL
    print("Registering display to LVGL...")
    display = RGBDisplay(
        data_bus=rgb_bus,
        display_width=LCD_WIDTH,
        display_height=LCD_HEIGHT,
        color_space=lv.COLOR_FORMAT.RGB565 # 16 pins correspond to RGB565
    )
    display.init()
    
    # 6. Initialize GT911 touch screen
    print("Initializing GT911 touch driver...")
    
    i2c_gt911 = I2C.Device(
        bus = i2c_bus, 
        dev_id = gt911.I2C_ADDR,
        reg_bits=16
    )
    touch = GT911(
        device=i2c_gt911,
        reset_pin=TOUCH_RST_PIN,
        interrupt_pin=TOUCH_INT_PIN,
    )
    i2c_gt911.write_mem(GT911_COMMAND_REGISTER, GT911_COORDINATE_MODE)
    
    i2c_dht20 = I2C.Device(bus=i2c_bus, dev_id=DHT20.I2C_ADDR, reg_bits=8)
    try:
        dht20 = DHT20(i2c_dht20)
    except OSError as error:
        print("DHT20 unavailable:", error)
        dht20 = None

    return display, touch, stc8, dht20

def SetFlag( obj, flag, value):
    if (value):
        obj.add_flag(flag)
    else:
        obj.remove_flag(flag)
    return

# COMPONENTS

def Button1_eventhandler(event_struct):
   event = event_struct.get_code()
   if event == lv.EVENT.CLICKED and True:
      LED.value(1)
   return

def Button2_eventhandler(event_struct):
   event = event_struct.get_code()
   if event == lv.EVENT.CLICKED and True:
      LED.value(0)
   return

def create_lvgl_ui():
    ui_Screen1 = lv.obj()
    SetFlag(ui_Screen1, lv.obj.FLAG.SCROLLABLE, False)
    ui_Screen1.set_style_bg_color(lv.color_hex(0xEFF6DB), lv.PART.MAIN | lv.STATE.DEFAULT )
    ui_Screen1.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    # ui_Screen1.set_style_bg_img_src( ui_images.TemporaryImage, lv.PART.MAIN | lv.STATE.DEFAULT )

    ui_Button1 = lv.button(ui_Screen1)
    ui_Button1.set_width(85)
    ui_Button1.set_height(85)
    ui_Button1.set_x(208)
    ui_Button1.set_y(-90)
    ui_Button1.set_align( lv.ALIGN.CENTER)
    SetFlag(ui_Button1, lv.obj.FLAG.SCROLLABLE, False)
    SetFlag(ui_Button1, lv.obj.FLAG.SCROLL_ON_FOCUS, True)
        # ========== LVGL 9.4 MicroPython Correct gradient settings（Default state） ==========
    # Set gradient direction (top to bottom)
    ui_Button1.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.DEFAULT)
    # Set gradient start color (top)
    ui_Button1.set_style_bg_grad_color(lv.color_hex(0xFFF9C4), lv.PART.MAIN | lv.STATE.DEFAULT)
    # Set gradient end color (bottom)
    ui_Button1.set_style_bg_color(lv.color_hex(0xFFE032), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Button1.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    # ui_Button1.set_style_bg_img_src( ui_images.ui_img_off_png, lv.PART.MAIN | lv.STATE.DEFAULT )
    # ========== LVGL 9.4 MicroPython Correct gradient settings（Pressed state） ==========
    ui_Button1.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button1.set_style_bg_grad_color(lv.color_hex(0xFFE032), lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button1.set_style_bg_color(lv.color_hex(0xFFE032), lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button1.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.PRESSED )
    ui_Button1.add_event_cb(Button1_eventhandler, lv.EVENT.ALL, None)
    ui_Button1.set_style_shadow_width(8, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Button1.set_style_shadow_color(lv.color_hex(0xFFEB3B), lv.PART.MAIN | lv.STATE.DEFAULT)  # Glowing shadow
    
    ui_LabelOn = lv.label(ui_Button1)
    ui_LabelOn.set_text("ON")
    ui_LabelOn.set_align( lv.ALIGN.CENTER)
    ui_LabelOn.set_style_text_color(lv.color_hex(0x000000), lv.PART.MAIN | lv.STATE.DEFAULT )
    ui_LabelOn.set_style_text_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    ui_LabelOn.set_style_text_font( lv.font_montserrat_40, lv.PART.MAIN | lv.STATE.DEFAULT )

    ui_Button2 = lv.button(ui_Screen1)
    ui_Button2.set_width(85)
    ui_Button2.set_height(85)
    ui_Button2.set_x(205)
    ui_Button2.set_y(40)
    ui_Button2.set_align( lv.ALIGN.CENTER)
    SetFlag(ui_Button2, lv.obj.FLAG.SCROLLABLE, False)
    SetFlag(ui_Button2, lv.obj.FLAG.SCROLL_ON_FOCUS, True)
    # ========== LVGL 9.4 MicroPython Correct gradient settings（Default state） ==========
    # Set gradient direction (top to bottom)
    ui_Button2.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.DEFAULT)
    # Set gradient start color (top)
    ui_Button2.set_style_bg_grad_color(lv.color_hex(0x9E9E9E), lv.PART.MAIN | lv.STATE.DEFAULT)
    # Set gradient end color (bottom)
    ui_Button2.set_style_bg_color(lv.color_hex(0x616161), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Button2.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    # ui_Button2.set_style_bg_img_src( ui_images.ui_img_off_png, lv.PART.MAIN | lv.STATE.DEFAULT )
    # ========== LVGL 9.4 MicroPython Correct gradient settings（Pressed state） ==========
    ui_Button2.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button2.set_style_bg_grad_color(lv.color_hex(0x616161), lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button2.set_style_bg_color(lv.color_hex(0x616161), lv.PART.MAIN | lv.STATE.PRESSED)
    ui_Button2.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.PRESSED )
    ui_Button2.add_event_cb(Button2_eventhandler, lv.EVENT.ALL, None)

    ui_LabelOff = lv.label(ui_Button2)
    ui_LabelOff.set_text("OFF")
    ui_LabelOff.set_align( lv.ALIGN.CENTER)
    ui_LabelOff.set_style_text_color(lv.color_hex(0x000000), lv.PART.MAIN | lv.STATE.DEFAULT )
    ui_LabelOff.set_style_text_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    ui_LabelOff.set_style_text_font( lv.font_montserrat_40, lv.PART.MAIN | lv.STATE.DEFAULT )

    ui_Image1 = lv.image(ui_Screen1)
    # ui_Image1.set_src(ui_images.ui_img_background1_png)
    ui_Image1.set_width(lv.SIZE_CONTENT)	# 1
    ui_Image1.set_height(lv.SIZE_CONTENT)   # 1
    ui_Image1.set_x(-90)
    ui_Image1.set_y(-14)
    ui_Image1.set_align( lv.ALIGN.CENTER)
    SetFlag(ui_Image1, lv.obj.FLAG.ADV_HITTEST, True)
    SetFlag(ui_Image1, lv.obj.FLAG.SCROLLABLE, False)

    ui_Label1 = lv.label(ui_Screen1)
    ui_Label1.set_text("")
    ui_Label1.set_width(450)	# 1
    ui_Label1.set_height(60)   # 1
    ui_Label1.set_x(-100)
    ui_Label1.set_y(-89)
    ui_Label1.set_style_radius(10, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label1.set_align( lv.ALIGN.CENTER)
    ui_Label1.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label1.set_style_bg_grad_color(lv.color_hex(0xBBDEFB), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label1.set_style_bg_color(lv.color_hex(0x0000FB), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label1.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    # ui_Label1.set_style_pad_ver(lv.SIZE_CONTENT, lv.PART.MAIN | lv.STATE.DEFAULT)
    # ui_Label1.set_style_text_align(lv.TEXT_ALIGN.CENTER, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label1.set_style_text_color(lv.color_hex(0x000000), lv.PART.MAIN | lv.STATE.DEFAULT )
    ui_Label1.set_style_text_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    ui_Label1.set_style_text_font( lv.font_montserrat_40, lv.PART.MAIN | lv.STATE.DEFAULT )

    ui_Label2 = lv.label(ui_Screen1)
    ui_Label2.set_text("")
    ui_Label2.set_width(450)	# 1
    ui_Label2.set_height(60)   # 1
    ui_Label2.set_x(-100)
    ui_Label2.set_y(40)
    ui_Label2.set_style_radius(10, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label2.set_align( lv.ALIGN.CENTER)
    ui_Label2.set_style_bg_grad_dir(lv.GRAD_DIR.VER, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label2.set_style_bg_grad_color(lv.color_hex(0xBBDEFB), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label2.set_style_bg_color(lv.color_hex(0x0000FB), lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label2.set_style_bg_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    # ui_Label2.set_style_pad_ver(lv.SIZE_CONTENT, lv.PART.MAIN | lv.STATE.DEFAULT)
    # ui_Label2.set_style_text_align(lv.TEXT_ALIGN.CENTER, lv.PART.MAIN | lv.STATE.DEFAULT)
    ui_Label2.set_style_text_color(lv.color_hex(0x000000), lv.PART.MAIN | lv.STATE.DEFAULT )
    ui_Label2.set_style_text_opa(255, lv.PART.MAIN| lv.STATE.DEFAULT )
    ui_Label2.set_style_text_font( lv.font_montserrat_40, lv.PART.MAIN | lv.STATE.DEFAULT )

    return ui_Screen1, ui_Label1, ui_Label2

def update_sensor(sensor, temperature_label, humidity_label):
    if sensor is not None:
        try:
            sensor.measure()
            temperature_label.set_text(f"temperature: {sensor.temperature():.1f} C")
            humidity_label.set_text(f"humidity: {sensor.humidity():.0f} %")
            return
        except OSError as error:
            print("DHT20 read failed:", error)
    temperature_label.set_text("temperature: --")
    humidity_label.set_text("humidity: --")


def main():
    display, touch, stc8, sensor = device_init()
    screen, temperature_label, humidity_label = create_lvgl_ui()
    LED.value(1)
    update_sensor(sensor, temperature_label, humidity_label)
    lv.screen_load(screen)
    lv.refr_now(lv.display_get_default())
    stc8.set_pwm_duty(STC8H1KXX.PWM_LCD_BL_EN, 50)
    print("Initialization complete, entering main loop...")

    last_tick = time.ticks_ms()
    last_measurement = last_tick
    while True:
        now = time.ticks_ms()
        lv.tick_inc(time.ticks_diff(now, last_tick))
        last_tick = now
        lv.timer_handler()
        if sensor is not None and time.ticks_diff(now, last_measurement) >= 1000:
            update_sensor(sensor, temperature_label, humidity_label)
            last_measurement = now
        time.sleep_ms(10)

if __name__ == "__main__":
    main()
