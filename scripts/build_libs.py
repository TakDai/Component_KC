#!/usr/bin/env python3
"""Télécharge depuis les dépôts officiels KiCad les symboles, empreintes et modèles 3D
listés dans bom/components.json et génère les bibliothèques Component_KC du repo."""
import json, re, sys, urllib.request, urllib.parse, pathlib
REF = "9.0.0"  # tag officiel KiCad (compatible KiCad 9 et 10; KiCad 10 lit les libs 9.0)
ROOT = pathlib.Path(__file__).resolve().parent.parent
RAW = "https://gitlab.com/kicad/libraries/{repo}/-/raw/{ref}/{path}"
def get(repo, path):
    url = RAW.format(ref=REF, repo=repo, path=urllib.parse.quote(path))
    for _ in range(3):
        try:
            with urllib.request.urlopen(url, timeout=60) as r: return r.read()
        except urllib.error.HTTPError as e:
            print(f"  ! {url}: {e}"); return None
        except Exception as e: err = e
    print(f"  ! {url}: {err}"); return None
def block(text, name):
    m = re.search(r'\n\t?\(symbol "%s"' % re.escape(name), text)
    if not m: return None
    i = m.start()+1; d = 0
    for j in range(i, len(text)):
        if text[j]=='(': d+=1
        elif text[j]==')':
            d-=1
            if d==0: return text[i:j+1]
cache, symbols, ok, missing = {}, {}, [], []
for c in json.load(open(ROOT/"bom/components.json")):
    lib, sym = c["symbol"].split(":")
    if lib not in cache:
        b = get("kicad-symbols", f"{lib}.kicad_sym"); cache[lib] = b.decode() if b else ""
    blk = block(cache[lib], sym)
    if blk:
        blk = blk.replace(f'(symbol "{sym}"', f'(symbol "{c["name"]}"', 1)
        blk = re.sub(r'(\(property "Footprint" )"[^"]*"', r'\1"Component_KC:%s"' % c["name"], blk, 1)
        extra = f'\n\t\t(property "Digikey" "{", ".join(c["digikey"])}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))'
        blk = blk.rstrip()[:-1] + extra + "\n\t)"
        symbols[c["name"]] = blk
    else: missing.append(("symbole", c["symbol"]))
    flib, fp = c["footprint"].split(":")
    data = get("kicad-footprints", f"{flib}.pretty/{fp}.kicad_mod")
    if not data: missing.append(("empreinte", c["footprint"])); continue
    txt = data.decode()
    for m in set(re.findall(r'\(model "([^"]+)"', txt)):
        base = m.split("/")[-1]; lib3d = m.split("/")[-2]
        d3 = get("kicad-packages3d", f"{lib3d}/{base}")
        if not d3 and base.endswith(".wrl"):  # certains modèles n'existent qu'en .step
            base = base[:-4] + ".step"; d3 = get("kicad-packages3d", f"{lib3d}/{base}")
            m_new = m.rsplit("/",1)[0] + "/" + base
        else: m_new = m
        if d3: (ROOT/"3dmodels/Component_KC.3dshapes"/base).write_bytes(d3)
        else: missing.append(("3D", m))
        txt = txt.replace(m, "${COMPONENT_KC_DIR}/3dmodels/Component_KC.3dshapes/" + base)
    txt = re.sub(r'\(footprint "[^"]+"', f'(footprint "{c["name"]}"', txt, 1)
    (ROOT/"footprints/Component_KC.pretty"/f'{c["name"]}.kicad_mod').write_text(txt)
    ok.append(c["name"])
hdr = '(kicad_symbol_lib\n\t(version 20231120)\n\t(generator "build_libs")\n\t(generator_version "8.0")\n'
(ROOT/"symbols/Component_KC.kicad_sym").write_text(hdr + "\n".join(symbols.values()) + "\n)\n")
print("OK:", ok); print("Manquants:", missing)
