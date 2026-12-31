#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Optional Android staging pass. No source font edits or font subsetting."""
import argparse
import collections
import hashlib
import os
import tempfile
from pathlib import Path
import struct
import zlib
import brotli

def encode(raw, cache, window=22, group=False):
    compressed = None
    cache_path = None
    if cache:
        domain = f"BFG1-q11-w{window}-".encode() if group else b"BF01-q11-"
        key = hashlib.sha256(domain + brotli.__version__.encode() + raw).hexdigest()
        cache_path = cache/key
        if cache_path.exists():
            cached = cache_path.read_bytes()
            try:
                if brotli.decompress(cached) == raw:
                    compressed = cached
            except brotli.error:
                pass
    if compressed is None:
        compressed = brotli.compress(raw, quality=11, lgwin=window)
        if cache_path:
            with tempfile.NamedTemporaryFile(dir=cache, delete=False) as temporary:
                temporary.write(compressed)
                temporary_path = temporary.name
            os.replace(temporary_path, cache_path)
    if brotli.decompress(compressed) != raw:
        raise RuntimeError("Font data round-trip mismatch")
    return compressed

def family(path):
    rel = path.removeprefix("fonts/")
    if "/" in rel:
        return rel.split("/",1)[0]
    for prefix in ("FreeSerif", "NotoSans"):
        if rel.startswith(prefix):
            return prefix
    return rel

def stage(args):
    if args.cache:
        args.cache.mkdir(parents=True, exist_ok=True)
    fonts = sorted(p for p in (args.assets/"fonts").rglob("*")
                   if p.is_file() and p.suffix.lower() in (".ttf",".otf"))
    groups = collections.defaultdict(list)
    for font in fonts:
        groups[family(font.relative_to(args.assets).as_posix())].append(font)
    bundle_number = 0
    total = 0
    for group in groups.values():
        available = []
        for font in group:
            raw = font.read_bytes()
            if not 0 < len(raw) <= 16*1024*1024:
                continue
            compressed = encode(raw,args.cache)
            payload = b"BF01"+struct.pack("<I",len(raw))+compressed
            plain_size = len(zlib.compress(raw,level=9))-6
            use_pack = len(payload)+256 < plain_size
            available.append((font,raw,payload,use_pack,plain_size))
        if args.solid and len(available) > 1:
            raw = b"".join(x[1] for x in available)
            if len(raw) <= 16*1024*1024 and len(available)<=64:
                # Bounded family-local Brotli window; avoid a 16MiB all-font
                # decoder ring buffer when a smaller window suffices.
                window = min(24,max(10,(len(raw)-1).bit_length()))
                payload = bytearray(b"BFG1"+struct.pack("<H",len(available)))
                for font,data,_,_,_ in available:
                    path = font.relative_to(args.assets).as_posix().encode()
                    if len(path)>256:
                        raise ValueError("Font bundle path too long")
                    payload.extend(struct.pack("<HII",len(path),len(data),zlib.crc32(data)))
                    payload.extend(path)
                payload.extend(encode(raw,args.cache,window,group=True))
                alternative = sum(len(x[2]) if x[3] else x[4] for x in available)
                if len(payload)+1024 < alternative:
                    target = args.assets/f"fonts/bundles/group-{bundle_number}.brfont"
                    target.parent.mkdir(parents=True,exist_ok=True)
                    target.write_bytes(payload)
                    for font,*_ in available:font.unlink()
                    bundle_number+=1
                    total+=alternative-len(payload)
                    continue
        for font,_,payload,use_pack,_ in available:
            if use_pack:
                font.with_name(font.name+".brfont").write_bytes(payload)
                font.unlink()
    if bundle_number:
        (args.assets/"fonts/bundle-count.txt").write_text(str(bundle_number),encoding="ascii")
    print(f"Solid font bundles: {bundle_number}, {total:,} bytes saved over individual packs")

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("assets",type=Path)
    parser.add_argument("--cache",type=Path)
    parser.add_argument("--solid",action="store_true")
    stage(parser.parse_args())
