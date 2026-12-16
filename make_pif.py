#!/usr/bin/env python3
"""Write a Windows 95 PIF for the adjacent FAKEBSOD.EXE."""

from pathlib import Path
import struct


BASE_SIZE = 0x171
HEADER_SIZE = 22
WIN386_SIZE = 104
VMM_SIZE = 428
PIFEX_OFFSET = BASE_SIZE
WIN386_HEADER = PIFEX_OFFSET + HEADER_SIZE
VMM_HEADER = WIN386_HEADER + HEADER_SIZE
WIN386_DATA = VMM_HEADER + HEADER_SIZE
VMM_DATA = WIN386_DATA + WIN386_SIZE
FILE_SIZE = VMM_DATA + VMM_SIZE

VMM_FLAGS1 = 170
VMM_FLAGS3 = 196
VMM_FLAGS4 = 214
RESERVE_WINDOWS_KEYS = 0x0020 | 0x0040 | 0x0080 | 0x0100 | 0x0200 | 0x0400 | 0x0800


def put_u16(buf: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<H", buf, offset, value)


def put_u32(buf: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<I", buf, offset, value)


def section_header(name: str, next_header: int, data_offset: int, data_size: int) -> bytes:
    encoded = name.encode("ascii")
    if len(encoded) >= 16:
        raise ValueError("PIF section names must fit in 15 bytes plus NUL")
    return (
        encoded
        + bytes(16 - len(encoded))
        + struct.pack("<HHH", next_header, data_offset, data_size)
    )


# Shown in the PIF's "Cmd line" field after the program name; at most 63 characters.
PARAMETERS = b"@FAKEBSOD.TXT"


def make_pif() -> bytes:
    pif = bytearray(FILE_SIZE)

    # Classic 369-byte header used by Windows PIF readers.
    title = b"Fake BSOD - DOS"
    pif[0x02 : 0x02 + len(title)] = title
    put_u16(pif, 0x20, 0x0280)  # desired conventional memory: 640 KiB
    put_u16(pif, 0x22, 0x0000)  # no extra minimum
    program = b"FAKEBSOD.EXE\0"
    pif[0x24 : 0x24 + len(program)] = program
    pif[0xA5 : 0xA5 + len(PARAMETERS)] = PARAMETERS
    pif[0x63] = 0x10  # close the DOS session window on exit
    pif[0x64] = 0       # use the current drive
    pif[0x65:0x67] = b".\0"  # work alongside this PIF and executable
    pif[0xE5] = 0       # default text video mode
    pif[0xE6] = 1       # one text-mode page

    # The section chain is the standard Windows 95 layout: PIFEX, Win386, then VMM 4.0.
    pif[PIFEX_OFFSET : PIFEX_OFFSET + HEADER_SIZE] = section_header(
        "MICROSOFT PIFEX", WIN386_HEADER, 0, BASE_SIZE
    )
    pif[WIN386_HEADER : WIN386_HEADER + HEADER_SIZE] = section_header(
        "WINDOWS 386 3.0", VMM_HEADER, WIN386_DATA, WIN386_SIZE
    )
    pif[VMM_HEADER : VMM_HEADER + HEADER_SIZE] = section_header(
        "WINDOWS VMM 4.0", 0xFFFF, VMM_DATA, VMM_SIZE
    )

    # Windows 386 settings: priorities 100/50, no special EMS/XMS requirement,
    # the documented full-screen flag (bit 3), and reserve Windows hotkeys for DOS.
    put_u16(pif, WIN386_DATA + 0, 0x0280)
    put_u16(pif, WIN386_DATA + 2, 0)
    put_u16(pif, WIN386_DATA + 4, 100)
    put_u16(pif, WIN386_DATA + 6, 50)
    put_u16(pif, WIN386_DATA + 8, 0xFFFF)
    put_u16(pif, WIN386_DATA + 10, 0)
    put_u16(pif, WIN386_DATA + 12, 0xFFFF)
    put_u16(pif, WIN386_DATA + 14, 0)
    put_u32(pif, WIN386_DATA + 16, 0x00000008 | RESERVE_WINDOWS_KEYS)
    put_u16(pif, WIN386_DATA + 20, 0x001F)  # standard text/video handling flags
    pif[WIN386_DATA + 40 : WIN386_DATA + 40 + len(PARAMETERS)] = PARAMETERS

    # Windows 95 VMM settings: block the screen saver, reserve Windows shortcut keys,
    # take exclusive mouse ownership, and enable full-screen mode.
    put_u16(pif, VMM_DATA + VMM_FLAGS1, 0x0020)  # disallow screen saver
    put_u16(pif, VMM_DATA + 184, 0x0101)
    put_u16(pif, VMM_DATA + VMM_FLAGS3, RESERVE_WINDOWS_KEYS)
    put_u16(pif, VMM_DATA + VMM_FLAGS4, 0x0002)  # exclusive mouse use

    # Classic PIF checksum covers bytes 2 through 0x170, modulo 256.
    pif[1] = sum(pif[2:BASE_SIZE]) & 0xFF
    return bytes(pif)


if __name__ == "__main__":
    output = Path(__file__).with_name("FAKEBSOD.PIF")
    output.write_bytes(make_pif())
    print(f"Wrote {output.name} ({FILE_SIZE} bytes)")
