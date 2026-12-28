import os
import vfs

from machine import SDCard


SD_MOUNT_POINT = "/sd"
SD_CLK_PIN = 43
SD_CMD_PIN = 44
SD_D0_PIN = 39


def test_file_write():
    name = "p4test.txt"
    existing_names = {entry.lower() for entry in os.listdir(SD_MOUNT_POINT)}
    suffix = 0
    while name in existing_names:
        suffix += 1
        name = f"p4test{suffix}.txt"
    path = SD_MOUNT_POINT + "/" + name
    content = "Hello from ESP32-P4 MicroPython!\n"
    output = open(path, "w")
    try:
        with output:
            if output.write(content) != len(content):
                raise OSError("Incomplete SD card write")
        with open(path, "r") as input_file:
            if input_file.read() != content:
                raise OSError("SD card readback mismatch")
    finally:
        os.remove(path)
    print("SD card write and readback passed")


def main():
    card = SDCard(
        slot=0, width=1, clk=SD_CLK_PIN, cmd=SD_CMD_PIN,
        data_pins=(SD_D0_PIN,), freq=20000000,
    )
    try:
        vfs.mount(card, SD_MOUNT_POINT)
        try:
            print("SD card mounted at", SD_MOUNT_POINT)
            for entry in sorted(os.listdir(SD_MOUNT_POINT)):
                print(entry)
            stats = os.statvfs(SD_MOUNT_POINT)
            print("Capacity:", stats[1] * stats[2], "bytes")
            print("Free:", stats[1] * stats[3], "bytes")
            test_file_write()
        finally:
            vfs.umount(SD_MOUNT_POINT)
    finally:
        card.deinit()


if __name__ == "__main__":
    main()
