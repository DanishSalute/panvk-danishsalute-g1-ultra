"""Turn off sparse shader scratch memory on Mali v14 in panvk_faux123 v2.0.0.

Two instructions change. Both only affect the v14 code; other GPUs run the
same code as before.

1. TLS (same as g1fix1): the v14 call goes straight to the plain allocator,
   the path PANVK_TLS_SPARSE=0 takes. Fixes DEVICE_LOST.
2. WLS: the v14 call to the sparse workgroup memory allocator becomes
   "return NULL", the result PANVK_WLS_SPARSE=0 gives. The caller then uses
   plain memory. Fixes square lighting artifacts in Monster Hunter World.

usage: python patch.py <original .so> <patched .so>
"""
import hashlib
import struct
import sys

ORIGINAL_SHA256 = "31fdc15e5a8becd21e813bcd363eec4fcb50efc7f9df957149b696e72a6b15ba"
TEXT_BIAS = 0x1000         # .text: address minus file offset

TLS_V14_CALL = 0x12BEAEC   # address of the v14 call
TLS_SPARSE_ALLOC = 0xDE86BC
TLS_PLAIN_ALLOC = 0xDE8108

WLS_V14_CALL = 0x12D6414   # address of the v14 call
WLS_SPARSE_ALLOC = 0xDE8C18
MOV_X0_XZR = struct.pack("<I", 0xAA1F03E0)


def bl(source, target):
    """Encode an AArch64 BL instruction."""
    return struct.pack("<I", 0x94000000 | (((target - source) >> 2) & 0x3FFFFFF))


def replace(data, address, old, new):
    offset = address - TEXT_BIAS
    if data[offset:offset + 4] != old:
        sys.exit(f"error: the expected instruction was not found at {address:#x}")
    data[offset:offset + 4] = new


def main(source, target):
    data = bytearray(open(source, "rb").read())
    if hashlib.sha256(data).hexdigest() != ORIGINAL_SHA256:
        sys.exit("error: this is not the faux123 v2.0.0 library")

    replace(data, TLS_V14_CALL, bl(TLS_V14_CALL, TLS_SPARSE_ALLOC), bl(TLS_V14_CALL, TLS_PLAIN_ALLOC))
    replace(data, WLS_V14_CALL, bl(WLS_V14_CALL, WLS_SPARSE_ALLOC), MOV_X0_XZR)
    open(target, "wb").write(data)
    print(hashlib.sha256(data).hexdigest())


if __name__ == "__main__":
    main(*sys.argv[1:])
