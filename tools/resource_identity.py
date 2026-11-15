"""Deterministic checksums for domain documents, independent of source formats."""
import json
import zlib


def crc(document):
    return zlib.crc32(json.dumps(document, ensure_ascii=False, sort_keys=True,
                              separators=(',', ':')).encode('utf-8')) & 0xffffffff
