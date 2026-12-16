#!/usr/bin/env python3
"""Makes the Workbench icons (dist/MXBike.info, dist/Disk.info) from the
game's icon (assets/icon/icon_1024.png in the Win/Mac repos), reduced to the
four standard Workbench colours so it works on any Workbench from 2.0 on.

    python3 tools/make_icons.py path/to/icon_1024.png
"""
import struct
import sys

from PIL import Image

W, H = 48, 40  # icon image size in pixels (Workbench icons are lores-ish)
# Workbench 2.0+ default pens: 0 grey, 1 black, 2 white, 3 blue
WB = [(149, 149, 149), (0, 0, 0), (255, 255, 255), (59, 103, 162)]


def pen(r, g, b, a):
    if a < 128:
        return 0
    # pick by what the pixel is, not just nearest colour, so the picture reads
    if r > 200 and g > 200 and b > 170:
        return 2  # sun, rider's helmet
    if r > 190 and g < 170 and b < 110:
        return 2  # orange bodywork
    if b > r + 20:
        return 3 if (r + g + b) > 260 or b > 150 else 1  # sky; dark blue jersey
    if r > 190 and g > 140:
        return 2  # light dirt edge
    if r + g + b < 140:
        return 1  # tyres, outlines
    return 1 if r < 150 else 0  # dark brown dirt black, lighter dirt grey


def image_data(path):
    src = Image.open(path).convert("RGBA").resize((W, H), Image.LANCZOS)
    words = (W + 15) // 16
    planes = [bytearray(), bytearray()]
    for y in range(H):
        rows = [[0] * (words * 16), [0] * (words * 16)]
        for x in range(W):
            p = pen(*src.getpixel((x, y)))
            rows[0][x] = p & 1
            rows[1][x] = (p >> 1) & 1
        for k in range(2):
            for i in range(0, words * 16, 8):
                byte = 0
                for bit in rows[k][i:i + 8]:
                    byte = (byte << 1) | bit
                planes[k].append(byte)
    return bytes(planes[0] + planes[1])


def gadget(w, h):
    # struct Gadget (44 bytes); GadgetRender is "present", SelectRender none
    return struct.pack(
        ">IhhhhHHHIIIIIHI",
        0, 0, 0, w, h,
        0x0005,   # GFLG_GADGIMAGE | GFLG_GADGHBOX... (backfill complement)
        0x0003,   # RELVERIFY | GADGIMMEDIATE
        0x0001,   # BOOLGADGET
        1, 0, 0, 0, 0,
        0,
        1,        # UserData: icon revision 1 (Workbench 2.0+)
    )


def image_struct(w, h):
    return struct.pack(">hhhhhIBBI", 0, 0, w, h, 2, 1, 3, 0, 0)


def string(s):
    b = s.encode("latin-1") + b"\0"
    return struct.pack(">I", len(b)) + b


NO_POS = 0x80000000


def tool_icon(data):
    head = struct.pack(">HH", 0xE310, 1) + gadget(W, H)
    head += struct.pack(">BBIIIIIII", 3, 0, 0, 0, NO_POS, NO_POS, 0, 0, 16384)
    return head + image_struct(W, H) + data


def disk_icon(data):
    head = struct.pack(">HH", 0xE310, 1) + gadget(W, H)
    head += struct.pack(">BBIIIIIII", 1, 0, 1, 0, NO_POS, NO_POS, 1, 0, 0)
    # DrawerData: struct NewWindow (48 bytes) + CurrentX/Y
    nw = struct.pack(">hhhhBBIIIIIIIhhhhH", 40, 30, 300, 120, 255, 255, 0, 0, 0, 0, 0, 0, 0, 90, 40, -1, -1, 1)
    dd = nw + struct.pack(">ii", 0, 0)
    # revision 1 icons put DrawerData2 (flags, view modes) after the image data
    dd2 = struct.pack(">IH", 0, 0)
    return head + dd + image_struct(W, H) + data + string("SYS:System/DiskCopy") + dd2


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else "icon_1024.png"
    data = image_data(src)
    with open("dist/MXBike.info", "wb") as f:
        f.write(tool_icon(data))
    with open("dist/Disk.info", "wb") as f:
        f.write(disk_icon(data))
    # preview for checking the pens
    prev = Image.new("RGB", (W, H))
    words = (W + 15) // 16
    n = words * 2 * H
    for y in range(H):
        for x in range(W):
            i = y * words * 2 + x // 8
            b0 = (data[i] >> (7 - x % 8)) & 1
            b1 = (data[n + i] >> (7 - x % 8)) & 1
            prev.putpixel((x, y), WB[b0 | (b1 << 1)])
    prev.resize((W * 4, H * 4), Image.NEAREST).save("build/icon_preview.png")


if __name__ == "__main__":
    main()
