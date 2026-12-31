#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Sign copies of a driver in every way the code integrity tests need
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
#
# usage: testsign.py <unsigned driver, or - for an empty image> <output directory>
# Every run makes new keys and keeps none of them, so replace all files together.
import os
import sys
import tempfile

from signing import (ANY_USAGE, RSA_DIGESTS, SERVER_AUTH, TIME_STAMPING, Certificate, Issuer, Key, attach, catalog,
                     directory_offset, empty_image, fix_checksum, oid, sign_content)

EXPIRED = ('20200101000000Z', '20201231235959Z')
FUTURE = ('20480101000000Z', '20491231235959Z')


def main():
    source = empty_image()
    if sys.argv[1] != '-':
        with open(sys.argv[1], 'rb') as file:
            source = bytearray(file.read())
    output = sys.argv[2]
    entry = directory_offset(source)
    assert source[entry:entry + 8] == bytes(8), 'the driver is signed already'
    source += bytes(-len(source) % 8)

    def variant(text):
        image = bytearray(source)
        stub = image.index(b'This program', 0, 256)
        image[stub:stub + 12] = text.encode().ljust(12)[:12]
        fix_checksum(image)
        return bytes(image)

    def write(file_name, data):
        with open(os.path.join(output, file_name), 'wb') as file:
            file.write(data)

    with tempfile.TemporaryDirectory() as directory:
        key, small = Key(directory), Key(directory, 1024)
        root = Certificate(Key(directory), 'LiberNT test root', authority=True)
        middle = Certificate(Key(directory), 'LiberNT test issuer', root, authority=True)
        own = Certificate(key, 'LiberNT test signer')
        leaf = Certificate(key, 'LiberNT test leaf', middle)
        forged = Certificate(Key(directory), 'LiberNT test forged root', authority=True, break_signature=True)
        narrow = Certificate(Key(directory), 'LiberNT test narrow root', authority=True, usage=SERVER_AUTH)
        # The last number of the algorithm is one that nobody has assigned
        other_signature = Certificate(Key(directory), 'LiberNT test issuer', authority=True)
        known = oid(RSA_DIGESTS['sha256'])
        other_signature.data = other_signature.data.replace(known, known[:-1] + b'\x63')
        other_key = Certificate(middle.key, 'LiberNT test issuer', root, authority=True)
        known = oid('1.2.840.113549.1.1.1')
        other_key.data = other_key.data.replace(known, known[:-1] + b'\x63')
        signers = {
            'self': (own, {}),
            'chain': (leaf, {'chain': (middle, root)}),
            'noroot': (leaf, {'chain': (middle,)}),
            'nochain': (leaf, {}),
            'nocert': (own, {'include': False}),
            'expired': (Certificate(key, 'LiberNT test expired', validity=EXPIRED), {}),
            'future': (Certificate(key, 'LiberNT test future', validity=FUTURE), {}),
            'server': (Certificate(key, 'LiberNT test server', usage=SERVER_AUTH), {}),
            'nousage': (Certificate(key, 'LiberNT test no usage', usage=None), {}),
            'keyusage': (Certificate(key, 'LiberNT test key usage', key_usage=b'\x05\x20'), {}),
            'rsa1024': (Certificate(small, 'LiberNT test small'), {}),
            'certsha1': (Certificate(key, 'LiberNT test old', digest='sha1'), {}),
            'badcert': (Certificate(key, 'LiberNT test forged', break_signature=True), {}),
            'badissuer': (Certificate(key, 'LiberNT test forged leaf', middle, break_signature=True),
                          {'chain': (middle, root)}),
            'notca': (Certificate(key, 'LiberNT test below a leaf', own), {'chain': (own,)}),
            'badroot': (Certificate(key, 'LiberNT test below a forged root', forged), {'chain': (forged,)}),
            'othersig': (leaf, {'chain': (other_signature,)}),
            'otherkey': (leaf, {'chain': (other_key,)}),
            'badother': (own, {'chain': (forged,)}),
            'anyusage': (Certificate(key, 'LiberNT test any usage', usage=ANY_USAGE), {}),
            'caserver': (Certificate(key, 'LiberNT test below a server', narrow), {'chain': (narrow,)}),
            'unknown': (Certificate(key, 'LiberNT test unknown', unknown=True), {}),
            'badsig': (own, {'break_signature': True}),
            'baddigest': (own, {'break_digest': True}),
            'noattrs': (own, {'attributes': False}),
            'sha1': (own, {'digest': 'sha1'}),
            'sha384': (own, {'digest': 'sha384'}),
            'sha512': (own, {'digest': 'sha512'}),
        }

        # The limits: what one key, one signature and one file may cost
        def limited(text, bits=1024, exponent_bits=17):
            signer = Key(directory, bits, exponent_bits)
            issuer = Certificate(signer, 'LiberNT test ' + text, authority=True)
            signers[text] = Certificate(signer, 'LiberNT test ' + text), {}
            signers['ca' + text] = Certificate(small, 'LiberNT test leaf', issuer), {'chain': (issuer,)}

        def line(signer, length, broken):
            """A chain of so many certificates, the last one with a wrong signature or not"""
            chain = [Certificate(signer, 'LiberNT test level 0', authority=True, break_signature=broken)]
            for level in range(1, length):
                chain.insert(0, Certificate(signer, 'LiberNT test level %d' % level, chain[0], authority=True))
            return chain

        for bits in (1016, 1024, 4096, 4104):
            limited('key%d' % bits, bits)
        for bits in (63, 64, 1016):
            limited('exp%d' % bits, exponent_bits=bits)

        other = Certificate(key, 'LiberNT test issuer', authority=True)
        ring = [Certificate(small, 'LiberNT test ring', Issuer(key, 'LiberNT test other ring'), authority=True),
                Certificate(key, 'LiberNT test other ring', Issuer(small, 'LiberNT test ring'), authority=True)]
        first, *rest = line(small, 10, True)
        beyond, *above = line(small, 11, True)
        signers.update({
            'many': (own, {'chain': (forged,) * 40}),
            'rightfirst': (leaf, {'chain': (middle, other)}),
            'rightlast': (leaf, {'chain': (other, middle)}),
            'tenth': (first, {'chain': rest}),
            'eleventh': (beyond, {'chain': above}),
            'ring': (Certificate(small, 'LiberNT test ring leaf', ring[1]), {'chain': (ring[1], ring[0])}),
            'badstamp': (own, {'stamp': (Certificate(small, 'LiberNT test stamp', ring[1],
                                               usage=TIME_STAMPING), ring)}),
        })
        for case, (signer, options) in signers.items():
            image = variant(case)
            write(case + '.sys', attach(image, sign_content(image, signer, **options)))

        image = variant('unsigned')
        write('unsigned.sys', image)

        image = variant('changed')
        changed = attach(image, sign_content(image, own))
        changed[changed.index(b'changed', 0, 256)] ^= 1
        fix_checksum(changed)
        write('changed.sys', changed)

        image = variant('nested')
        write('nested.sys', attach(image, sign_content(image, own, digest='sha1', nested=sign_content(image, own))))

        # Six signatures fail at the very last check of a chain with the slowest keys that count
        slow = Key(directory, 1024, 63)
        (bad, *bad_chain), (good, *good_chain) = line(slow, 10, True), line(slow, 10, False)
        for case, count in (('nested6', 5), ('nested7', 6)):
            image = variant(case)
            wrong = sign_content(image, bad, chain=bad_chain)
            write(case + '.sys', attach(image, sign_content(image, bad, chain=bad_chain, nested=wrong * count +
                                                            sign_content(image, good, chain=good_chain))))

        for case, signer in (('catalog', own), ('catexpired', signers['expired'][0]),
                             ('catserver', signers['server'][0])):
            image = variant(case)
            write(case + '.sys', image)
            write(case + '.cat', catalog(image, signer))

        for case, certificate in (('own', own), ('root', root)):
            write(case + '.cer', certificate.data)


main()
