"""Turn off sparse device TLS on Mali v14 in panvk_faux123 v2.0.0.

Each GPU generation has its own call to the function that reads
PANVK_TLS_SPARSE. This sends the v14 call straight to the plain allocator,
which is the path PANVK_TLS_SPARSE=0 takes. One instruction changes.

usage: python patch.py <original .so> <patched .so>
"""
import hashlib
import struct
import sys

ORIGINAL_SHA256 = "31fdc15e5a8becd21e813bcd363eec4fcb50efc7f9df957149b696e72a6b15ba"
V14_CALL = 0x12BEAEC       # address of the v14 call
SPARSE_ALLOC = 0xDE86BC    # tries sparse TLS first
PLAIN_ALLOC = 0xDE8108     # same arguments, no sparse TLS
TEXT_BIAS = 0x1000         # .text: address minus file offset


def bl(source, target):
    """Encode an AArch64 BL instruction."""
    return struct.pack("<I", 0x94000000 | (((target - source) >> 2) & 0x3FFFFFF))


def main(source, target):
    data = bytearray(open(source, "rb").read())
    if hashlib.sha256(data).hexdigest() != ORIGINAL_SHA256:
        sys.exit("error: this is not the faux123 v2.0.0 library")

    offset = V14_CALL - TEXT_BIAS
    if data[offset:offset + 4] != bl(V14_CALL, SPARSE_ALLOC):
        sys.exit("error: the expected instruction was not found")

    data[offset:offset + 4] = bl(V14_CALL, PLAIN_ALLOC)
    open(target, "wb").write(data)
    print(hashlib.sha256(data).hexdigest())


if __name__ == "__main__":
    main(*sys.argv[1:])
