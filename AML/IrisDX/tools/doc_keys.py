#!/usr/bin/env python3
# doc_keys.py - isi tabel kunci di dokumen *.md dari IrisDX.ini (hasil tabel pengaturan di libIrisDX.so).
# Di dokumen: baris "<!-- kunci Bagian -->" ... "<!-- /kunci -->" diganti tabel kunci [Bagian].
#   python3 tools/doc_keys.py          tulis ulang semua *.md di folder IrisDX
#   python3 tools/doc_keys.py --check  hanya periksa (keluar 1 kalau ada yang tidak sama)
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def parse_ini(path):
    sections, cur, comment = {}, None, []
    for raw in open(path, encoding="utf-8"):
        line = raw.rstrip("\n")
        if line.startswith("["):
            cur = line.strip("[]")
            sections[cur] = []
            comment = []
        elif line.startswith(";"):
            comment.append(line[1:].strip())
        elif "=" in line and cur:
            key, val = line.split("=", 1)
            dflt, rng = "", ""
            desc = []
            for c in comment:
                m = re.match(r"bawaan (\S+) \((.*)\)$", c)
                if m:
                    dflt, rng = m.group(1), m.group(2)
                else:
                    desc.append(c)
            sections[cur].append((key.strip(), dflt, rng, " ".join(desc)))
            comment = []
        elif not line.strip():
            if cur and sections[cur] == [] and comment:
                comment = []                      # keterangan bagian (sebelum kunci pertama)
    return sections


def table(sec, keys):
    out = ["| Kunci | Bawaan | Batas | Keterangan |", "|---|---|---|---|"]
    for k, d, r, t in keys:
        t = t.replace("|", "\\|")
        out.append(f"| `{k}` | {d} | {r} | {t} |")
    return "\n".join(out)


def main():
    check = "--check" in sys.argv
    secs = parse_ini(os.path.join(ROOT, "IrisDX.ini"))
    bad = 0
    pat = re.compile(r"(<!-- kunci (\w+) -->\n)(.*?)(<!-- /kunci -->)", re.S)
    for name in sorted(os.listdir(ROOT)):
        if not name.endswith(".md"):
            continue
        path = os.path.join(ROOT, name)
        text = open(path, encoding="utf-8").read()

        def rep(m):
            sec = m.group(2)
            if sec not in secs:
                print(f"{name}: bagian [{sec}] tidak ada di IrisDX.ini")
                return m.group(0)
            return m.group(1) + table(sec, secs[sec]) + "\n" + m.group(4)

        new = pat.sub(rep, text)
        if new != text:
            if check:
                print(f"{name}: tabel kunci tidak sama dengan IrisDX.ini")
                bad += 1
            else:
                open(path, "w", encoding="utf-8").write(new)
                print(f"{name}: tabel kunci diperbarui")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
