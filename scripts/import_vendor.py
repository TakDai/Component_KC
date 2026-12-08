#!/usr/bin/env python3
"""Importe dans Component_KC les archives .zip téléchargées chez Digi-Key / Mouser
(Ultra Librarian, SnapMagic/SnapEDA, Samacsys...). Déposez les zips dans vendor/ puis lancez ce script.
Extrait .kicad_mod -> footprints, .kicad_sym -> fusionné dans le .kicad_sym, .step/.stp/.wrl -> 3dmodels."""
import pathlib, re, sys, zipfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
FP = ROOT/"footprints/Component_KC.pretty"; M3 = ROOT/"3dmodels/Component_KC.3dshapes"
SYM = ROOT/"symbols/Component_KC.kicad_sym"
def blocks(text):
    out, i = [], 0
    while True:
        m = re.search(r'\n\t?\(symbol "([^"]+)"', text[i:])
        if not m: return out
        s = i + m.start() + 1; d = 0
        for j in range(s, len(text)):
            d += (text[j] == '(') - (text[j] == ')')
            if d == 0: break
        out.append((m.group(1), text[s:j+1])); i = j + 1
        # ignorer les sous-symboles (NOM_0_1)
def top_level(text):
    res, depth, i = [], 0, 0
    for m in re.finditer(r'\(symbol "([^"]+)"', text):
        if re.match(r".+_\d+_\d+$", m.group(1)): continue
        s = m.start(); d = 0
        for j in range(s, len(text)):
            d += (text[j] == '(') - (text[j] == ')')
            if d == 0: break
        res.append((m.group(1), text[s:j+1]))
    return res
n = 0
for z in sorted((ROOT/"vendor").glob("*.zip")):
    with zipfile.ZipFile(z) as zf:
        for name in zf.namelist():
            base = pathlib.Path(name).name; ext = base.lower().rsplit(".", 1)[-1]
            data = zf.read(name)
            if ext == "kicad_mod":
                t = data.decode(errors="ignore")
                t = re.sub(r'\(model "[^"]*?([^/\\"]+)"', r'(model "${COMPONENT_KC_DIR}/3dmodels/Component_KC.3dshapes/\1"', t)
                (FP/base).write_text(t); n += 1
            elif ext in ("step", "stp", "wrl"):
                M3.mkdir(parents=True, exist_ok=True); (M3/base).write_bytes(data); n += 1
            elif ext == "kicad_sym":
                lib = SYM.read_text()
                for sname, blk in top_level(data.decode(errors="ignore")):
                    if f'(symbol "{sname}"' in lib: continue
                    # pointer l'empreinte vers la lib Component_KC
                    blk = re.sub(r'(\(property "Footprint" ")[^":]*:', r'\1Component_KC:', blk, 1)
                    lib = lib.rstrip()[:-1] + "\n\t" + blk + "\n)\n"; n += 1
                SYM.write_text(lib)
    print("importé:", z.name)
print(n, "fichiers")
