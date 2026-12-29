#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Analyze actual SDL buffer submission timestamps collected with the Linux shim.
Report first swap, first-to-second, median early gap and longest early gap.
Native frame timing is not Android process/SurfaceFlinger timing.
"""
import argparse
import re
import statistics
from pathlib import Path

parser=argparse.ArgumentParser()
parser.add_argument("logs",type=Path,nargs="+")
parser.add_argument("--window-ms",type=float,default=2000)
args=parser.parse_args()
for path in args.logs:
    values=[float(m.group(1)) for m in re.finditer(r"^PORT_SWAP ([0-9.]+) [0-9.]+$",path.read_text(errors="replace"),re.M)]
    if len(values)<2:
        print(f"{path.name}: insufficient swaps ({len(values)})")
        continue
    gaps=[b-a for a,b in zip(values, values[1:]) if a-values[0]<args.window_ms]
    print(f"{path.name}: first={values[0]:.1f} ms; second={values[1]-values[0]:.1f} ms later; "
          f"median early gap={statistics.median(gaps):.1f} ms; max early gap={max(gaps):.1f} ms; frames={len(gaps)+1}")
