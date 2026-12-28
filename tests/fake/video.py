"""Writes a small H.264 video as screenrecord does: a blue picture, then a green one that stays.

Its blocks are not compressed (I_PCM), so that no encoder is needed.
"""
import sys
import time

WIDTH, HEIGHT = 3, 7  # in blocks of 16 pixels
BLUE, GREEN = (41, 240, 110), (145, 54, 34)


class Bits:
    def __init__(self):
        self.text = ""

    def bits(self, value, count):
        self.text += format(value, "0%db" % count)
        return self

    def number(self, *values):  # Exp-Golomb
        for v in values:
            b = format(v + 1, "b")
            self.text += "0" * (len(b) - 1) + b
        return self

    def align(self):
        self.text += "0" * (-len(self.text) % 8)

    def unit(self, kind):
        self.text += "1"
        self.align()
        data, out, zeros = int(self.text, 2).to_bytes(len(self.text) // 8, "big"), bytearray(), 0
        for byte in data:
            if zeros >= 2 and byte <= 3:
                out.append(3)
                zeros = 0
            out.append(byte)
            zeros = zeros + 1 if byte == 0 else 0
        return b"\0\0\0\1" + bytes([kind]) + bytes(out)


def picture(color, number):
    b = Bits().number(0, 7, 0).bits(0, 4).number(number).bits(0, 2).number(0)
    for _ in range(WIDTH * HEIGHT):
        b.number(25)
        b.align()
        for value, count in zip(color, (256, 64, 64)):
            b.text += format(value, "08b") * count
    return b.unit(0x65)


size = Bits().bits(66, 8).bits(0, 8).bits(30, 8).number(0, 0, 2, 1).bits(0, 1).number(WIDTH - 1, HEIGHT - 1).bits(0b11000, 5)
# frame_mbs_only, direct_8x8, no cropping, no VUI; the last bit ends it
size.text = size.text[:-1]
out = sys.stdout.buffer
out.write(size.unit(0x67) + Bits().number(0, 0).bits(0, 2).number(0, 0, 0).bits(0, 3).number(0, 0, 0).bits(0, 3).unit(0x68))
out.write(picture(BLUE, 0))
out.flush()
time.sleep(0.5)
out.write(picture(GREEN, 1))
out.flush()
time.sleep(60)
