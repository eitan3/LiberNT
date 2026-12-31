#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Sign an empty image so that the check of its signature costs much, up to and beyond the limits
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
#
# usage: signwork.py <output directory>
# Every run makes new keys and keeps none of them, so replace all files together.
import os
import sys
import tempfile

from signing import (CODE_SIGNING, TIME_STAMPING, Certificate, Issuer, Key, attach, catalog, empty_image,
                     sign_content)

ROOT = 'LiberNT test root'


def leaf(key, issuer=None, usage=CODE_SIGNING):
    return Certificate(key, 'LiberNT test signer', issuer, usage=usage, organization='Microsoft Corporation')


def main():
    image = bytes(empty_image())

    def write(name, data):
        with open(os.path.join(sys.argv[1], name), 'wb') as file:
            file.write(data)

    def write_image(name, signer, **options):
        write(name + '.sys', attach(image, sign_content(image, signer, **options)))

    with tempfile.TemporaryDirectory() as directory:
        key, other = Key(directory), Key(directory)
        root = Certificate(Key(directory), ROOT, authority=True)
        middle = Certificate(other, 'LiberNT test issuer', root, authority=True)
        good = leaf(key, middle)
        stamp = (leaf(key, middle, TIME_STAMPING), (middle,))
        write('root.der', root.data)
        write_image('good', good, chain=(middle,), stamp=stamp)

        unknown = leaf(key)
        bad = sign_content(image, unknown)
        last = sign_content(image, good, chain=(middle,))
        write_image('nested6', unknown, nested=bad * 5 + last)
        write_image('nested7', unknown, nested=bad * 6 + last)
        write_image('noattrs', unknown, attributes=False, nested=last)

        for bits in (63, 64):
            slow = Key(directory, exponent_bits=bits)
            write_image('exponent%d' % bits, leaf(slow, middle), chain=(middle,))
            issuer = Certificate(slow, 'LiberNT test slow issuer', root, authority=True)
            write_image('issuer%d' % bits, leaf(key, issuer), chain=(issuer,))
        for bits in (4096, 4104):
            issuer = Certificate(Key(directory, bits), 'LiberNT test large issuer', root, authority=True)
            write_image('key%d' % bits, leaf(key, issuer), chain=(issuer,))
        slowest = Certificate(Key(directory, exponent_bits=2040), 'LiberNT test slowest', authority=True)
        write_image('unused', good, chain=(middle, slowest, issuer))
        write_image('slowest', leaf(key, slowest), chain=(slowest,))

        # The longest chain Mbed TLS follows, and every issuer has the name of the root, so each step tries the root too
        pair = Key(directory), Key(directory)
        chain = [Certificate(pair[step % 2], ROOT, Issuer(pair[1 - step % 2], ROOT), authority=True)
                 for step in range(9)]
        signer = leaf(pair[1], chain[0])
        long = {'chain': chain, 'stamp': (leaf(pair[1], chain[0], TIME_STAMPING), chain)}
        write_image('worst', signer, nested=sign_content(image, signer, **long) * 8, **long)

        write('good.cat', catalog(image, good, chain=(middle,), stamp=stamp))
        write('worst.cat', catalog(image, signer, **long))


main()
