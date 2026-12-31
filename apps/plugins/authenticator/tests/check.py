#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compares the codes and base32 with Python's for random secrets."""
import base64
import hashlib
import hmac
import random
import subprocess
import sys


def expected_code(secret, counter, digits):
    digest = hmac.new(secret, counter.to_bytes(8, "big"),
                      hashlib.sha1).digest()
    offset = digest[19] & 15
    number = int.from_bytes(digest[offset:offset + 4], "big") & 0x7fffffff
    return number % 10 ** digits


def main(program, count):
    random.seed(1)
    cases = [(random.randbytes(random.randint(1, 256)),
              random.getrandbits(random.choice([8, 32, 63])),
              random.randint(1, 9)) for _ in range(count)]
    text = "".join(f"{secret.hex()} {counter} {digits}\n"
                   for secret, counter, digits in cases)
    lines = subprocess.run([program, "codes"], input=text, text=True,
                           capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == count
    wrong = 0
    for case, line in zip(cases, lines):
        base32 = base64.b32encode(case[0]).decode().rstrip("=")
        wrong += line != f"{expected_code(*case)} {base32} 1"
    print(f"{count} codes compared with Python's, {wrong} wrong")
    return wrong


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], 5000) != 0)
