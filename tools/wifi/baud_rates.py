"""Crystal rates for the TexElec 16C550. No hardware and no network.

The UART crystal is 14.7456 MHz, divided by 16, so the top rate is 921600
and the divisor is 921600 / baud. ser_div(SER_X14, baud/100) is
(x + b/2) / b, at least 1. The desktop stays at 57600 until a try on the
machine holds: 460800 and 921600 can overrun the 16-byte FIFO in the
vertical blank, and this script does not claim they work.
"""
from __future__ import annotations

BASE = 14745600 // 16  # 921600
SER_X14 = 9216
# baud, divisor, ser_fast step index (0=60, 1=30, 2=15, 3=8, 4=4)
LADDER = (
    (57600, 16, 1),
    (115200, 8, 1),
    (230400, 4, 2),
    (460800, 2, 3),
    (921600, 1, 4),
)


def ser_div(x: int, baud100: int) -> int:
    q = (x + baud100 // 2) // baud100
    return q if q else 1


def atb_b100(cmd: str) -> int:
    """baud/100 from ATB<baud>. The last two zeros are the suffix."""
    p = cmd[3:]
    e = 0
    while e < len(p) and p[e].isdigit():
        e += 1
    if e < 3:
        return 576
    v = 0
    for ch in p[: e - 2]:
        v = v * 10 + (ord(ch) - 48)
    return v or 576


def main() -> None:
    assert BASE == 921600
    for baud, div, _pace in LADDER:
        assert BASE % div == 0, baud
        assert BASE // div == baud
        got = ser_div(SER_X14, baud // 100)
        assert got == div, (baud, got, div)
        assert atb_b100("ATB%d" % baud) == baud // 100
    # the two ATB commands Wi-Fi already sends
    assert atb_b100("ATB115200") == 1152
    assert atb_b100("ATB57600") == 576
    assert atb_b100("ATB9600") == 96
    assert atb_b100("ATB300") == 3
    print("baud ladder ok: " + ", ".join(str(b) for b, _, _ in LADDER))
    print("default stays 57600; this did not talk to a machine")


if __name__ == "__main__":
    main()
