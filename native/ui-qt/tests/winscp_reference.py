#!/usr/bin/env python3
"""WinSCP format interoperability fixture from 6184cbcc2, test keys only."""
import base64, hashlib, os, sys
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

EXT, MAGIC = ".aesctr.enc", b"aesctr.........."


def ctr(key, salt, data):
    c = Cipher(algorithms.AES(key), modes.CTR(salt)).encryptor()
    return c.update(data) + c.finalize()


def name_of(key, stored):
    if not stored.endswith(EXT):
        return None
    b = stored[:-len(EXT)].replace("_", "/")
    try:
        raw = base64.b64decode(b + "=" * (-len(b) % 4), validate=True)
        return ctr(key, raw[:16], raw[16:]).decode("utf-8")
    except ValueError:             # only looks like one, or another key
        return None


def stored_name(key, name):
    salt = os.urandom(16)
    return base64.b64encode(salt + ctr(key, salt, name.encode("utf-8"))).decode().replace("/", "_").rstrip("=") + EXT


def contents(key, path):
    data = open(path, "rb").read()
    if not data:
        return data
    if data[:16] != MAGIC or len(data) < 32:
        raise SystemExit("not an encrypted file: %s" % path)
    return ctr(key, data[16:32], data[32:])


def entries(key, top, shown=""):
    for n in sorted(os.listdir(top)):
        path, plain = os.path.join(top, n), name_of(key, n)
        name = shown + (n if plain is None else plain)
        yield path, name, plain is not None
        if os.path.isdir(path):
            yield from entries(key, path, name + "/")
