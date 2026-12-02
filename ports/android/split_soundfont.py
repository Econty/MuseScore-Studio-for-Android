#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the versioned Android sound pack assets from the upstream MS Basic SF3."""

import argparse
import hashlib
import json
import shutil
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RELEASE = "ms-basic-1"
FAMILIES = (
    ("pianos", "Pianos"), ("chromatic-percussion", "Chromatic percussion"),
    ("organs", "Organs"), ("guitars", "Guitars"), ("basses", "Basses"),
    ("strings", "Strings"), ("ensembles", "Ensembles"), ("brass", "Brass"),
    ("reeds", "Reeds"), ("pipes", "Pipes"), ("synth-leads", "Synth leads"),
    ("synth-pads", "Synth pads"), ("synth-effects", "Synth effects"),
    ("ethnic", "Ethnic instruments"), ("percussive", "Percussive instruments"),
    ("sound-effects", "Sound effects"), ("drums", "Drum kits"),
)
FORMATS = {
    b"phdr": "<20sHHHIII", b"pbag": "<HH", b"pmod": "<HHhHH", b"pgen": "<HH",
    b"inst": "<20sH", b"ibag": "<HH", b"imod": "<HHhHH", b"igen": "<HH",
    b"shdr": "<20sIIIIIBbHH",
}
INSTRUMENT = 41
SAMPLE = 53


def chunks(data):
    offset = 0
    while offset < len(data):
        name, length = struct.unpack_from("<4sI", data, offset)
        start = offset + 8
        end = start + length
        offset = end + length % 2
        if offset > len(data):
            raise ValueError(f"Truncated chunk {name}")
        yield name, data[start:end]


def chunk(name, data):
    return struct.pack("<4sI", name, len(data)) + data + bytes(len(data) % 2)


def refs(bags, generators, start, end, operator):
    return {value for opcode, value in generators[bags[start][0]:bags[end][0]] if opcode == operator}


def subset(tables, prefix, header, bag_index, selected, operator, remap):
    headers = tables[header]
    bag, gen, mod = (prefix + kind for kind in (b"bag", b"gen", b"mod"))
    bags, generators, modulators = (tables[name] for name in (bag, gen, mod))
    out_headers, out_bags, out_generators, out_modulators = [], [], [], []
    for index in selected:
        row = headers[index]
        out_headers.append((*row[:bag_index], len(out_bags), *row[bag_index + 1:]))
        for zone in range(row[bag_index], headers[index + 1][bag_index]):
            first_gen, first_mod = bags[zone]
            last_gen, last_mod = bags[zone + 1]
            out_bags.append((len(out_generators), len(out_modulators)))
            out_generators.extend((op, remap[value] if op == operator else value)
                                  for op, value in generators[first_gen:last_gen])
            out_modulators.extend(modulators[first_mod:last_mod])

    terminal = headers[-1]
    out_headers.append((*terminal[:bag_index], len(out_bags), *terminal[bag_index + 1:]))
    out_bags.append((len(out_generators), len(out_modulators)))
    out_generators.append(generators[-1])
    out_modulators.append(modulators[-1])
    return {header: out_headers, bag: out_bags, gen: out_generators, mod: out_modulators}


def make_pack(info, sample_data, tables, presets):
    instruments = set()
    for index in presets:
        instruments.update(refs(tables[b"pbag"], tables[b"pgen"], tables[b"phdr"][index][3],
                                tables[b"phdr"][index + 1][3], INSTRUMENT))
    instruments = sorted(instruments)

    samples = set()
    for index in instruments:
        samples.update(refs(tables[b"ibag"], tables[b"igen"], tables[b"inst"][index][1],
                            tables[b"inst"][index + 1][1], SAMPLE))
    headers = tables[b"shdr"]
    # Preserve both members of linked stereo pairs, including unused partners.
    pending = list(samples)
    while pending:
        sample = pending.pop()
        link, kind = headers[sample][-2:]
        if kind & 0x0e and link not in samples:
            samples.add(link)
            pending.append(link)
    samples = sorted(samples)
    sample_ids = {key: i for i, key in enumerate(samples)}

    compressed = bytearray()
    out_samples = []
    for index in samples:
        name, start, end, loop_start, loop_end, rate, pitch, correction, link, kind = headers[index]
        data = sample_data[start:end]
        if not (kind & 0x10 and kind in (17, 18, 20, 24) and data.startswith(b"OggS")):
            raise ValueError("Expected an Ogg Vorbis sample in MS Basic")
        offset = len(compressed)
        compressed.extend(data)
        out_samples.append((name, offset, len(compressed), loop_start, loop_end, rate, pitch, correction,
                            sample_ids[link] if kind & 0x0e else 0, kind))

    # Make the declared SMPL payload even. Some SoundFont readers skip it by size.
    compressed.extend(bytes(len(compressed) % 2))
    out_samples.append(headers[-1])
    pdta = subset(tables, b"p", b"phdr", 3, presets, INSTRUMENT, {key: i for i, key in enumerate(instruments)})
    pdta.update(subset(tables, b"i", b"inst", 1, instruments, SAMPLE, sample_ids))
    pdta[b"shdr"] = out_samples
    hydra = b"".join(chunk(key, b"".join(struct.pack(fmt, *row) for row in pdta[key]))
                     for key, fmt in FORMATS.items())
    return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info)
                 + chunk(b"LIST", b"sdta" + chunk(b"smpl", compressed))
                 + chunk(b"LIST", b"pdta" + hydra))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--header", type=Path, help="Write the C++ catalog used by the app")
    args = parser.parse_args()

    source = (ROOT / "share/sound/MS Basic.sf3").read_bytes()
    if source[:4] != b"RIFF" or source[8:12] != b"sfbk":
        raise ValueError("Expected an SF3 SoundFont")
    lists = {data[:4]: data[4:] for key, data in chunks(source[12:]) if key == b"LIST"}
    tables = {key: list(struct.iter_unpack(FORMATS[key], data)) for key, data in chunks(lists[b"pdta"])}
    sample_data = dict(chunks(lists[b"sdta"]))[b"smpl"]
    grouped = [[] for _ in FAMILIES]
    for index, (_, program, bank, *_) in enumerate(tables[b"phdr"][:-1]):
        grouped[16 if bank == 128 else program // 8].append(index)

    args.output.mkdir(parents=True, exist_ok=True)
    manifest = {"release": RELEASE, "source_sha256": hashlib.sha256(source).hexdigest(),
                "license": "MS_Basic_License.md", "packs": []}
    shutil.copyfile(ROOT / "share/sound/MS Basic_License.md", args.output / manifest["license"])
    preset_rows = []
    for pack, ((slug, label), presets) in enumerate(zip(FAMILIES, grouped)):
        name = f"ms-basic-{slug}.sf3"
        data = make_pack(lists[b"INFO"], sample_data, tables, presets)
        (args.output / name).write_bytes(data)
        patches = []
        for preset in presets:
            _, program, bank, *_ = tables[b"phdr"][preset]
            patches.append({"bank": bank, "program": program})
            preset_rows.append((bank, program, pack))
        manifest["packs"].append({"file": name, "label": label, "bytes": len(data),
                                  "sha256": hashlib.sha256(data).hexdigest(), "presets": patches})

    if len(set((b, p) for b, p, _ in preset_rows)) != len(preset_rows):
        raise ValueError("Duplicate bank/program pair in MS Basic")
    (args.output / "catalog.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    if args.header:
        rows = ['// SPDX-License-Identifier: GPL-3.0-only',
                '// Generated by ports/android/split_soundfont.py.', '#pragma once', '',
                'namespace muse::android {', f'inline constexpr char soundPackRelease[] = "{RELEASE}";',
                'inline constexpr SoundPack soundPacks[] = {']
        for info in manifest["packs"]:
            rows.append(f'    {{ "{info["file"]}", "{info["label"]}", {info["bytes"]}, "{info["sha256"]}" }},')
        rows.extend(['};', 'inline constexpr SoundPreset soundPresets[] = {'])
        for bank, program, pack in sorted(preset_rows):
            rows.append(f'    {{ {bank}, {program}, {pack} }},')
        rows.extend(['};', '}', ''])
        args.header.write_text("\n".join(rows), encoding="utf-8")


if __name__ == "__main__":
    main()
