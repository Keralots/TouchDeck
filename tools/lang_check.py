#!/usr/bin/env python3
"""Check the screen language packs in src/lang against the keys in lang.h.

python tools/lang_check.py          all packs
python tools/lang_check.py pl       one pack, with the list of keys it leaves to English

Errors (exit code 1): a key the enum does not have, a key listed twice, English
missing a key, or a text whose %s / %d / %u placeholders differ from English
(the firmware fills them in order, a mismatch can crash the deck).
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "lang")
ENTRY = re.compile(r'\{\s*(L_[A-Z0-9_]+)\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\}')
SPEC = re.compile(r"%(?:%|[-+ #0]*\d*(?:\.\d+)?[a-zA-Z])")


def keys_of_enum():
    text = open(os.path.join(ROOT, "lang.h"), encoding="utf-8").read()
    body = text[text.index("enum LangKey"):text.index("L_COUNT")]
    body = re.sub(r"//[^\n]*", "", body)
    return re.findall(r"\bL_[A-Z0-9_]+\b", body)


def entries(path):
    text = open(path, encoding="utf-8").read()
    text = re.sub(r"//[^\n]*", "", text)
    out = []
    for key, lits in ENTRY.findall(text):
        joined = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', lits))
        out.append((key, joined))
    return out


def specs(text):
    return [s for s in SPEC.findall(text) if s != "%%"]


def main():
    enum = keys_of_enum()
    known = set(enum)
    packs = sorted(f[5:-4] for f in os.listdir(ROOT) if f.startswith("lang_") and f.endswith(".cpp"))
    only = sys.argv[1] if len(sys.argv) > 1 else None
    en = dict(entries(os.path.join(ROOT, "lang_en.cpp")))
    errors = 0
    for code in packs:
        if only and code != only:
            continue
        rows = entries(os.path.join(ROOT, "lang_%s.cpp" % code))
        seen = {}
        for key, text in rows:
            if key not in known:
                print("%s: unknown key %s" % (code, key))
                errors += 1
            if key in seen:
                print("%s: %s listed twice" % (code, key))
                errors += 1
            seen[key] = text
            if code != "en" and key in en and key != "L_DATE_SHORT" and key != "L_DATE_LONG":
                if specs(text) != specs(en[key]):
                    print("%s: %s has %s, English has %s" % (code, key, specs(text), specs(en[key])))
                    errors += 1
        missing = [k for k in enum if k not in seen]
        if code == "en" and missing:
            print("en: missing %s" % ", ".join(missing))
            errors += len(missing)
        elif missing:
            print("%s: %d of %d keys translated, %d shown in English" % (code, len(enum) - len(missing), len(enum), len(missing)))
            if only:
                for k in missing:
                    print("  " + k)
        else:
            print("%s: complete (%d keys)" % (code, len(enum)))
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
