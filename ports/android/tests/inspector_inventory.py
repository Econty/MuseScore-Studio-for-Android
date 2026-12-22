# SPDX-License-Identifier: GPL-3.0-only
"""Print desktop inspector PIDs without an explicit Android binding, grouped by model."""
import re
from pathlib import Path

port = Path(__file__).resolve().parents[1]
desktop = port.parents[1] / "src/inspector/qml/MuseScore/Inspector"
source = (port / "app/score_properties.cpp").read_text()
bindings = set(re.findall(r"\{ Pid::(\w+),", source.split("constexpr Binding bindings[]")[1].split("static_assert")[0]))
models = set(re.findall(r"case InspectorModelType::TYPE_(\w+):", (desktop / "inspectormodelcreator.cpp").read_text()))
print("# Inspector model inventory")
print()
print("Reference: MuseScore Studio 4.7.8. The inspector sources match the bundled 4.7.7 tree.")
print("This static inventory compares property names. A match does not establish identical behavior.")
print()
print("## Desktop model types")
print()
print(", ".join(sorted(models - {"UNDEFINED"})))
print()
print("## Property bindings by source")
print()
print("| Desktop source | Matching IDs | IDs without a direct binding |")
print("| --- | ---: | --- |")
for path in sorted(desktop.rglob("*.cpp")):
    ids = set(re.findall(r"Pid::([A-Z0-9_]+)", path.read_text())) - {"END"}
    if ids:
        missing = ", ".join(sorted(ids - bindings)) or "—"
        print(f"| {path.relative_to(desktop)} | {len(ids & bindings)}/{len(ids)} | {missing} |")
