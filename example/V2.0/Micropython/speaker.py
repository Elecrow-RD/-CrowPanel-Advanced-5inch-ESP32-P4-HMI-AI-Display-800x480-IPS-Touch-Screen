import math
import time

import lcd
from i2c import I2C
from machine import I2S, Pin
from stc8h1kxx import STC8H1KXX


SAMPLE_RATE = 16000
BUFFER_BYTES = 8192
AMPLITUDE = 22000
PHRASES = (
    (262, 262, 392, 392, 440, 440, 392),
    (349, 349, 330, 330, 294, 294, 262),
    (392, 392, 349, 349, 330, 330, 294),
)
PHRASE_ORDER = (0, 1, 2, 2, 0, 1)


def render_note(frequency, duration_ms):
    frames = SAMPLE_RATE * duration_ms // 1000
    sound_frames = frames - SAMPLE_RATE // 50
    fade_frames = SAMPLE_RATE // 200
    phase_step = 2 * math.pi * frequency / SAMPLE_RATE
    pcm = bytearray(frames * 4)
    for frame in range(sound_frames):
        gain = min(frame, sound_frames - frame - 1, fade_frames) / fade_frames
        sample = int(AMPLITUDE * gain * math.sin(phase_step * frame)) & 0xFFFF
        offset = frame * 4
        pcm[offset] = pcm[offset + 2] = sample & 0xFF
        pcm[offset + 1] = pcm[offset + 3] = sample >> 8
    return pcm


def play_notes(melody):
    notes = {}
    for note in melody:
        if note not in notes:
            notes[note] = render_note(*note)
    silence = bytes(BUFFER_BYTES)
    bus = I2C.Bus(host=0, sda=45, scl=46, freq=400000)
    stc8 = STC8H1KXX(I2C.Device(bus=bus, dev_id=STC8H1KXX.I2C_ADDR))
    stc8.set_gpio_level(STC8H1KXX.GPIO_OUT_AUDIO_SD, 1)
    audio = None
    try:
        lcd.audio_power_init()
        time.sleep_ms(50)
        audio = I2S(
            1, sck=Pin(22), ws=Pin(21), sd=Pin(23),
            mode=I2S.TX, bits=16, format=I2S.STEREO,
            rate=SAMPLE_RATE, ibuf=BUFFER_BYTES,
        )
        stc8.set_gpio_level(STC8H1KXX.GPIO_OUT_AUDIO_SD, 0)
        time.sleep_ms(500)
        for note in melody:
            pcm = notes[note]
            if audio.write(pcm) != len(pcm):
                raise OSError("Incomplete I2S write")
        if audio.write(silence) != len(silence):
            raise OSError("Incomplete I2S write")
        time.sleep_ms(1000 * BUFFER_BYTES // (4 * SAMPLE_RATE) + 32)
    finally:
        try:
            stc8.set_gpio_level(STC8H1KXX.GPIO_OUT_AUDIO_SD, 1)
        finally:
            try:
                if audio is not None:
                    audio.deinit()
            finally:
                lcd.audio_power_deinit()


def main():
    melody = [
        (frequency, 600 if index == 6 else 300)
        for phrase in PHRASE_ORDER
        for index, frequency in enumerate(PHRASES[phrase])
    ]
    print("Playing Twinkle, Twinkle, Little Star")
    play_notes(melody)
    print("Playback complete")


if __name__ == "__main__":
    main()
