#!/usr/bin/env python3
"""Prepare our newly built development XEX for unsigned homebrew loading.

The Xbox loader's header digest layout follows OXDK cxex at commit
b175c2c16446f0af33b75cb49a7140d6a2cab3b5 (public domain).
This does not create a Microsoft signature. It is for consoles already able
to run unsigned homebrew, as required by the rest of this project.
"""
import argparse
import hashlib
from pathlib import Path
import struct

SYSTEM_FLAGS = 0x00030000
EXECUTION_INFO = 0x00040006
FILE_FORMAT = 0x000003FF

def u32(data, at):
    return struct.unpack_from('>I', data, at)[0]

def digest(data, security, payload):
    return hashlib.sha1(data[security + 0x17c:payload] + data[:security + 8]).digest()

def configure(source, destination, title_id=0x4A463336):
    data = bytearray(source.read_bytes())
    if len(data) < 24 or data[:4] != b'XEX2':
        raise ValueError('Expected a newly built XEX2 file')
    payload, security, count = u32(data, 8), u32(data, 16), u32(data, 20)
    old_end = 24 + count * 8
    if count > 256 or not old_end <= security or not security + 0x184 <= payload <= len(data):
        raise ValueError('Invalid XEX header bounds')
    if digest(data, security, payload) != data[security + 0x164:security + 0x178]:
        raise ValueError('Input XEX header digest does not match')
    entries = {u32(data, 24 + i * 8): u32(data, 28 + i * 8) for i in range(count)}
    if len(entries) != count:
        raise ValueError('Duplicate optional header')
    if any(data[old_end:security]):
        raise ValueError('Expected unused padding before the security header')
    format_offset = entries.get(FILE_FORMAT)
    if format_offset is None or not security + 0x184 <= format_offset <= payload - 8:
        raise ValueError('Missing or invalid file-format header')
    encryption, compression = struct.unpack_from('>HH', data, format_offset + 4)
    if compression not in (0, 1):
        raise ValueError('This helper requires our raw/basic SDK build')
    if compression == 1:
        descriptor_size = u32(data, format_offset)
        if descriptor_size < 8 or (descriptor_size - 8) % 8 or format_offset + descriptor_size > payload:
            raise ValueError('Invalid basic-compression descriptors')
        stored_size = sum(u32(data, at) for at in range(format_offset+8, format_offset+descriptor_size, 8))
        if stored_size != len(data) - payload:
            raise ValueError('Basic-compression data length does not match')
    if encryption == 1:
        # Development builds use the zero development key. No retail keys or
        # compressed commercial-title formats are handled by this build helper.
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        key_decoder = Cipher(algorithms.AES(bytes(16)), modes.ECB()).decryptor()
        session = key_decoder.update(bytes(data[security + 0x150:security + 0x160])) + key_decoder.finalize()
        decoder = Cipher(algorithms.AES(session), modes.CBC(bytes(16))).decryptor()
        image = decoder.update(bytes(data[payload:])) + decoder.finalize()
        if image[:2] != b'MZ':
            raise ValueError('Input is not the expected SDK development build')
        data[payload:] = image
        struct.pack_into('>H', data, format_offset + 4, 0)
    elif encryption != 0:
        raise ValueError('Unsupported encryption format')
    image = data[payload:]
    if len(image) < 64 or image[:2] != b'MZ':
        raise ValueError('Missing plaintext PE image')
    pe = struct.unpack_from('<I', image, 0x3c)[0]
    if pe > len(image) - 24 or image[pe:pe+4] != b'PE\0\0' or struct.unpack_from('<H', image, pe+4)[0] != 0x1f2:
        raise ValueError('Expected an Xbox 360 PowerPC executable')
    entries[SYSTEM_FLAGS] = entries.get(SYSTEM_FLAGS, 0) | 0x41
    # NoForceReboot (0) and InsecureSockets (6) match the project's xex.xml.
    new_count = len(entries) + (EXECUTION_INFO not in entries)
    new_end = 24 + new_count * 8
    execution = (new_end + 3) & ~3
    if execution + 24 > security:
        raise ValueError('Insufficient XEX header padding')
    if EXECUTION_INFO in entries:
        execution = entries[EXECUTION_INFO]
        if not security + 0x184 <= execution or execution + 24 > payload:
            raise ValueError('Unexpected execution-info location')
        struct.pack_into('>I', data, execution + 12, title_id)
    else:
        entries[EXECUTION_INFO] = execution
        struct.pack_into('>IIII4BI', data, execution, 0, 0, 0, title_id, 0, 0, 0, 0, 0)
    struct.pack_into('>I', data, 20, len(entries))
    for i, (key, value) in enumerate(sorted(entries.items())):
        struct.pack_into('>II', data, 24 + i * 8, key, value)
    data[security + 0x164:security + 0x178] = digest(data, security, payload)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(data)
    return {'title_id': hex(title_id), 'system_flags': hex(entries[SYSTEM_FLAGS]),
            'payload_sha256': hashlib.sha256(data[payload:]).hexdigest()}

if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('source', type=Path)
    p.add_argument('destination', type=Path)
    p.add_argument('--title-id', type=lambda x: int(x, 0), default=0x4A463336)
    a = p.parse_args()
    print(configure(a.source, a.destination, a.title_id))
