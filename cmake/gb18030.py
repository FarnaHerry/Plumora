"""Build compact, reversible GB18030 tables for the basic multilingual plane."""

import sys


def tables():
    # Two-byte sequences come first, followed by the four-byte BMP range.
    # Supplementary characters have a linear mapping and need no table.
    decode = []
    encode = [0] * 0x10000
    for code in range(0x80, 0x10000):
        if 0xD800 <= code <= 0xDFFF:
            continue
        data = chr(code).encode("gb18030")
        if len(data) == 2:
            a, b = data
            index = (a - 0x81) * 190 + b - 0x40 - (b > 0x7F)
        else:
            a, b, c, d = data
            index = 126 * 190 + (((a - 0x81) * 10 + b - 0x30) * 126 + c - 0x81) * 10 + d - 0x30
        encode[code] = index
        decode.append((index, code))
    decode.sort()
    if any(i != index for i, (index, _) in enumerate(decode)):
        raise ValueError("Non-bijective GB18030 mapping")
    return {"gb_decode": [code for _, code in decode], "gb_encode": encode}


with open(sys.argv[1], "w", encoding="ascii") as output:
    for name, values in tables().items():
        print("constexpr std::uint16_t", name, "[] = {", file=output)
        for i in range(0, len(values), 16):
            print(",".join(map(str, values[i:i + 16])) + ",", file=output)
        print("};", file=output)
