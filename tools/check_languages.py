"""Check the built-in translations against the UI and its format arguments."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def read_pack(code):
    values = {}
    for line in (ROOT / "lang" / f"{code}.lang").read_text(encoding="utf-8-sig").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        key, value = line.split("=", 1)
        if key in values or not value.strip():
            raise SystemExit(f"{code}: duplicate key or empty translation {key}")
        values[key] = value
    return values


def conversions(text):
    return re.findall(r"%[-+ #0-9.*hlLwIjzt]*.", text.replace("%%", "") + "\0")


reference = read_pack("example")
calls = {}
for path in (ROOT / "src").glob("*.cpp"):
    source = path.read_text(encoding="utf-8")
    for formatted, key, literals in re.findall(
        r'i18n_bi::tr(f?)\(\s*"([^"]+)",\s*((?:L"(?:\\.|[^"\\])*"\s*)+)', source
    ):
        default = "".join(re.findall(r'L"((?:\\.|[^"\\])*)"', literals))
        spec = conversions(default) if formatted else None
        if key in calls and calls[key] != spec:
            raise SystemExit(f"Inconsistent calls for {key}")
        calls[key] = spec

registry = (ROOT / "include" / "languages.def").read_text(encoding="utf-8")
packs = re.findall(r'KESTREL_LANG\((\d+), "([^"]+)", L"[^"]+", "lang/\2.lang"\)', registry)
codes = ["example"] + [code for _, code in packs]
if len(set(codes)) != len(codes) or len(set(n for n, _ in packs)) != len(packs):
    raise SystemExit("Duplicate code or resource ID")
if set(codes) != {p.stem for p in (ROOT / "lang").glob("*.lang")}:
    raise SystemExit("Check language registry against lang/*.lang")

for code in codes:
    table = read_pack(code)
    if table.keys() != calls.keys():
        raise SystemExit(f"{code}: missing {calls.keys() - table.keys()}, extra {table.keys() - calls.keys()}")
    for key, spec in calls.items():
        if spec is not None and conversions(table[key]) != spec:
            raise SystemExit(f"{code}: incompatible format for {key}")
print(f"Validated {len(reference)} strings in each of {len(codes)} languages.")
