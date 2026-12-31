# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Keys, certificates, signatures and catalogs for the code integrity tests
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
import hashlib
import os
import struct
import subprocess

CODE_SIGNING = '1.3.6.1.5.5.7.3.3'
SERVER_AUTH = '1.3.6.1.5.5.7.3.1'
ANY_USAGE = '2.5.29.37.0'
TIME_STAMPING = '1.3.6.1.5.5.7.3.8'
DIGESTS = {'sha1': '1.3.14.3.2.26', 'sha256': '2.16.840.1.101.3.4.2.1',
           'sha384': '2.16.840.1.101.3.4.2.2', 'sha512': '2.16.840.1.101.3.4.2.3'}
RSA_DIGESTS = {'sha1': '1.2.840.113549.1.1.5', 'sha256': '1.2.840.113549.1.1.11'}
VALID = ('20200101000000Z', '20491231235959Z')
EXPIRED = ('20200101000000Z', '20201231235959Z')
FUTURE = ('20480101000000Z', '20491231235959Z')


def der(tag, *parts):
    data = b''.join(parts)
    if len(data) < 128:
        return bytes([tag, len(data)]) + data
    size = len(data).to_bytes((len(data).bit_length() + 7) // 8, 'big')
    return bytes([tag, 0x80 | len(size)]) + size + data


def oid(text):
    values = [int(part) for part in text.split('.')]
    data = b''
    for value in [values[0] * 40 + values[1]] + values[2:]:
        group = [value & 0x7F]
        while value > 0x7F:
            value >>= 7
            group.insert(0, 0x80 | value & 0x7F)
        data += bytes(group)
    return der(6, data)


def integer(value):
    return der(2, value.to_bytes(value.bit_length() // 8 + 1, 'big'))


def sequence(*parts):
    return der(0x30, *parts)


def algorithm(text):
    return sequence(oid(text), der(5))


def set_of(tag, parts):
    return der(tag, *sorted(parts))


def contents(data):
    return data[2 + (data[1] & 0x7F if data[1] & 0x80 else 0):]


def name(text, organization=None):
    parts = [('2.5.4.10', organization)] if organization else []
    return sequence(*[der(0x31, sequence(oid(kind), der(0x0C, value.encode())))
                      for kind, value in parts + [('2.5.4.3', text)]])


def time(text):
    return der(0x17, text[2:].encode()) if text < '2050' else der(0x18, text.encode())


class Key:
    def __init__(self, directory, bits=2048, exponent_bits=17):
        self.path = os.path.join(directory, os.urandom(8).hex())
        exponent = 65537 if exponent_bits == 17 else (1 << exponent_bits) - 1
        # Not every exponent fits the primes of a try
        while subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-out', self.path,
                              '-pkeyopt', 'rsa_keygen_bits:%d' % bits,
                              '-pkeyopt', 'rsa_keygen_pubexp:%d' % exponent], capture_output=True).returncode:
            exponent -= 2
        self.public = subprocess.run(['openssl', 'pkey', '-in', self.path, '-pubout', '-outform', 'DER'],
                                     check=True, capture_output=True).stdout

    def sign(self, data, digest):
        return subprocess.run(['openssl', 'dgst', '-' + digest, '-sign', self.path], input=data, check=True,
                              capture_output=True).stdout


class Issuer:
    """One whose certificate does not exist yet"""
    def __init__(self, key, subject):
        self.key, self.subject = key, name(subject)


class Certificate:
    serial = 0x1000

    def __init__(self, key, subject, issuer=None, validity=VALID, usage=CODE_SIGNING, authority=False,
                 key_usage=None, digest='sha256', break_signature=False, unknown=False,
                 organization=None):
        Certificate.serial += 1
        self.key, self.subject, self.number = key, name(subject, organization), Certificate.serial
        self.issuer = issuer.subject if issuer else self.subject
        extensions = []
        if authority:
            extensions.append(sequence(oid('2.5.29.19'), der(1, b'\xFF'), der(4, sequence(der(1, b'\xFF')))))
        key_usage = key_usage or (b'\x01\x06' if authority else b'\x07\x80')
        extensions.append(sequence(oid('2.5.29.15'), der(1, b'\xFF'), der(4, der(3, key_usage))))
        if usage and (not authority or usage != CODE_SIGNING):
            extensions.append(sequence(oid('2.5.29.37'), der(4, sequence(oid(usage)))))
        if unknown:
            extensions.append(sequence(oid('2.999.1'), der(1, b'\xFF'), der(4, der(5))))
        body = sequence(der(0xA0, integer(2)), integer(self.number), algorithm(RSA_DIGESTS[digest]), self.issuer,
                        sequence(time(validity[0]), time(validity[1])), self.subject, key.public,
                        der(0xA3, sequence(*extensions)))
        signature = bytearray((issuer.key if issuer else key).sign(body, digest))
        signature[-1] ^= break_signature
        self.data = sequence(body, algorithm(RSA_DIGESTS[digest]), der(3, b'\0', bytes(signature)))


def fix_checksum(image):
    offset = int.from_bytes(image[60:64], 'little') + 24 + 64
    image[offset:offset + 4] = bytes(4)
    total = 0
    for index in range(0, len(image), 2):
        total += int.from_bytes(image[index:index + 2], 'little')
        total = (total & 0xFFFF) + (total >> 16)
    image[offset:offset + 4] = (total + len(image)).to_bytes(4, 'little')


def directory_offset(image):
    header = int.from_bytes(image[60:64], 'little') + 24
    return header + (112 if image[header:header + 2] == b'\x0B\x02' else 96) + 32


def image_digest(image, digest):
    checksum = int.from_bytes(image[60:64], 'little') + 24 + 64
    entry = directory_offset(image)
    data = image[:checksum] + image[checksum + 4:entry] + image[entry + 8:]
    return hashlib.new(digest, data).digest()


def indirect_data(image, digest, flags=b'\0'):
    return sequence(sequence(oid('1.3.6.1.4.1.311.2.1.15'), sequence(der(3, flags), der(0xA0, der(0xA2, der(0x80))))),
                    sequence(algorithm(DIGESTS[digest]), der(4, image_digest(image, digest))))


def signed_data(content_type, content, signer, chain=(), digest='sha256', break_signature=False, break_digest=False,
                attributes=True, include=True, nested=None, stamp=None, version=1):
    value = bytearray(hashlib.new(digest, contents(content)).digest())
    value[0] ^= break_digest
    if attributes:
        members = [sequence(oid('1.2.840.113549.1.9.3'), der(0x31, oid(content_type))),
                   sequence(oid('1.2.840.113549.1.9.4'), der(0x31, der(4, bytes(value)))),
                   sequence(oid('1.3.6.1.4.1.311.2.1.12'), der(0x31, sequence()))]
        signature = bytearray(signer.key.sign(set_of(0x31, members), digest))
        members = set_of(0xA0, members)
    else:
        signature = bytearray(signer.key.sign(contents(content), digest))
        members = b''
    signature[-1] ^= break_signature
    extra = [sequence(oid('1.3.6.1.4.1.311.2.4.1'), der(0x31, nested))] if nested else []
    extra += [timestamp(bytes(signature), *stamp)] if stamp else []
    extra = der(0xA1, *extra) if extra else b''
    certificates = der(0xA0, *[c.data for c in ([signer] if include else []) + list(chain)]) if include or chain else b''
    info = sequence(integer(1), sequence(signer.issuer, integer(signer.number)), algorithm(DIGESTS[digest]), members,
                    algorithm('1.2.840.113549.1.1.1'), der(4, bytes(signature)), extra)
    return sequence(oid('1.2.840.113549.1.7.2'),
                    der(0xA0, sequence(integer(version), der(0x31, algorithm(DIGESTS[digest])),
                                       sequence(oid(content_type), der(0xA0, content)), certificates, der(0x31, info))))


def timestamp(signature, signer, chain):
    info = sequence(integer(1), oid('2.999.1'),
                    sequence(algorithm(DIGESTS['sha256']), der(4, hashlib.sha256(signature).digest())),
                    integer(1), der(0x18, b'20260101000000Z'))
    return sequence(oid('1.3.6.1.4.1.311.3.3.1'),
                    der(0x31, signed_data('1.2.840.113549.1.9.16.1.4', der(4, info), signer, chain, version=3)))


def sign_content(image, signer, digest='sha256', **options):
    return signed_data('1.3.6.1.4.1.311.2.1.4', indirect_data(image, digest), signer, digest=digest, **options)


def attach(image, signature):
    signature += bytes(-len(signature) % 8)
    entry = directory_offset(image)
    result = bytearray(image)
    result[entry:entry + 8] = len(image).to_bytes(4, 'little') + (len(signature) + 8).to_bytes(4, 'little')
    result += (len(signature) + 8).to_bytes(4, 'little') + b'\x00\x02\x02\x00' + signature
    fix_checksum(result)
    return result


def catalog(image, signer, **options):
    digest = 'sha256'
    information = sequence(oid('1.3.6.1.4.1.311.12.2.3'), der(0x31, der(0x80)))
    data = sequence(oid('1.3.6.1.4.1.311.2.1.4'), der(0x31, indirect_data(image, digest, b'\x05\xA0')))
    members = [sequence(der(4, image_digest(image, digest)), set_of(0x31, [information, data])),
               sequence(der(4, image_digest(image, 'sha1')), der(0x31, information))]
    system = sequence(der(0x1E, 'OSAttr'.encode('utf-16-be')), integer(0x10010001),
                      der(4, '2:10.0\0'.encode('utf-16-le')))
    content = sequence(sequence(oid('1.3.6.1.4.1.311.12.1.1')), der(4, os.urandom(16)), time('20260101000000Z'),
                       sequence(oid('1.3.6.1.4.1.311.12.1.3'),
                                der(5)), sequence(*members),
                       der(0xA0, sequence(sequence(oid('1.3.6.1.4.1.311.12.2.1'), der(4, system)))))
    return signed_data('1.3.6.1.4.1.311.10.1', content, signer, **options)


def empty_image():
    image = bytearray(0x400)
    image[0:2], image[60:64] = b'MZ', (0x80).to_bytes(4, 'little')
    image[0x40:0x4C] = b'This program'
    image[0x80:0x98] = struct.pack('<4sHHIIIHH', b'PE', 0x8664, 1, 0, 0, 0, 240, 0x22)
    struct.pack_into('<HBBIIIIIQIIHHHHHHIIIIHH', image, 0x98, 0x20B, 1, 0, 0x200, 0, 0, 0x1000, 0x1000, 0x140000000,
                     0x1000, 0x200, 10, 0, 0, 0, 10, 0, 0, 0x2000, 0x200, 0, 1, 0)
    struct.pack_into('<I', image, 0x98 + 108, 16)
    struct.pack_into('<8sIIIIIIHHI', image, 0x98 + 240, b'.text', 0x200, 0x1000, 0x200, 0x200, 0, 0, 0, 0, 0x60000020)
    image[0x200:0x206] = b'\xB8\xA3\x00\x00\xC0\xC3'  # return STATUS_DEVICE_NOT_READY
    return image
