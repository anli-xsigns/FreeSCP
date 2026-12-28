"""Refresh or check Qt catalogs. Run with Qt Linguist tools on PATH."""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

here = Path(__file__).resolve().parent
root = here.parent
sources = sorted(p.name for p in root.iterdir() if p.suffix in (".cpp", ".h"))


def entries(path):
    return {(c.findtext("name"), m.findtext("source")): m
            for c in ET.parse(path).findall("context") for m in c.findall("message")}


def problems(source, forms, required):
    if len(forms) != required:
        return "wrong number of plural forms"
    tokens = lambda s: Counter(re.findall(r"%L?(?:[1-9]\d?|n)", s))
    for form in forms:
        if not form.strip():
            return "empty translation"
        if tokens(source) != tokens(form):
            return "placeholder mismatch"


def run(ts, update, check, report):
    language = ET.parse(ts).getroot().get("language")
    if not language:
        raise SystemExit("Set a TS target language first")
    inputs = ["i18n/notifications.h"] if ts.stem.startswith("notifications_") else sources
    command = [os.getenv("LUPDATE", "lupdate"), *inputs, "-no-obsolete", "-locations", "none",
               "-target-language", language, "-ts"]
    release = [os.getenv("LRELEASE", "lrelease"), "-nounfinished", str(ts), "-qm"]
    out = ts.with_suffix(".qm")
    with tempfile.TemporaryDirectory() as tmp:
        # lupdate cannot infer the FscText context of the cloud panels' trc wrapper.
        if inputs == sources:
            cloud = Path(tmp) / "cloud.cpp"
            keys = {key for panel in (root / name for name in inputs)
                    for key in re.findall(r'\btrc\((".*?")\)', panel.read_text())}
            cloud.write_text("".join(f"FscText::tr({key});\n" for key in sorted(keys)))
            command.insert(1, str(cloud))
        if update:
            subprocess.run(command + [str(ts)], cwd=root, check=True)
        expected = Path(tmp) / "reference.ts"
        subprocess.run(command + [str(expected)], cwd=root, check=True)
        reference = entries(expected)
        actual = entries(ts)
        missing, errors = [], []
        for key, item in reference.items():
            source = key[1]
            tr = actual[key].find("translation") if key in actual else None
            if tr is None or tr.get("type") in ("obsolete", "vanished", "unfinished"):
                missing.append(source)
                continue
            plural = item.get("numerus") == "yes"
            if plural != (actual[key].get("numerus") == "yes"):
                errors.append((key, "plural flag mismatch"))
            required = len(item.findall("translation/numerusform")) if plural else 1
            forms = [f.text or "" for f in tr.findall("numerusform")] if plural else [tr.text or ""]
            reason = problems(source, forms, required)
            if reason:
                errors.append((key, reason))
        for key in actual.keys() - reference.keys():
            errors.append((key, "obsolete message"))
        print(ts.name, len(reference), "messages,", len(missing), "English fallbacks")
        if report:
            for source in sorted(missing):
                print("untranslated", repr(source))
        if errors:
            raise SystemExit(str(errors))
        compiled = Path(tmp) / "result.qm"
        subprocess.run(release + [str(compiled)], check=True)
        if check:
            if not out.exists() or out.read_bytes() != compiled.read_bytes():
                raise SystemExit("Rebuild stale QM with the same Qt version")
        else:
            out.write_bytes(compiled.read_bytes())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ts", type=Path, nargs="?", default=here / "freescp_test.ts")
    parser.add_argument("--update", action="store_true", help="merge newly marked strings into a full catalog")
    parser.add_argument("--check", action="store_true", help="compare without replacing QM")
    parser.add_argument("--report", action="store_true", help="list every English fallback")
    args = parser.parse_args()
    assert problems("Count %n", ["Anzahl %n"], 2)
    assert problems("Error %1", ["Fehler %2"], 1)
    assert problems("Count %n", ["%n Datei", ""], 2)
    assert not problems("%1 %n", ["%n %1", "%n %1"], 2)
    run(args.ts.resolve(), args.update, args.check, args.report)
