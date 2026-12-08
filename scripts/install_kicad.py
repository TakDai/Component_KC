#!/usr/bin/env python3
"""Installe les bibliothèques Component_KC dans KiCad (symboles, empreintes, 3D).
Usage: python3 scripts/install_kicad.py [--version 9.0] [--uninstall]
Ajoute Component_KC aux tables sym-lib-table / fp-lib-table globales et définit
la variable COMPONENT_KC_DIR (chemin du repo) dans kicad_common.json."""
import argparse, json, os, pathlib, platform, re, shutil, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
NAME = "Component_KC"

def cfg_base():
    s = platform.system()
    if s == "Windows": return pathlib.Path(os.environ["APPDATA"]) / "kicad"
    if s == "Darwin": return pathlib.Path.home() / "Library/Preferences/kicad"
    return pathlib.Path(os.environ.get("XDG_CONFIG_HOME", pathlib.Path.home() / ".config")) / "kicad"

def versions(base):
    return sorted(p.name for p in base.iterdir() if p.is_dir() and re.fullmatch(r"\d+\.\d+", p.name)) if base.exists() else []

def update_table(path, kind, uri, remove):
    entry = f'  (lib (name "{NAME}")(type "KiCad")(uri "{uri}")(options "")(descr "Component_KC"))\n'
    head = f"({kind}\n  (version 7)\n"
    text = path.read_text() if path.exists() else head + ")\n"
    text = re.sub(r'  \(lib \(name "%s"\).*\n' % NAME, "", text)
    if not remove:
        text = text.rstrip().rstrip(")") .rstrip() + "\n" + entry + ")\n"
    path.write_text(text)

def update_common(path, remove):
    data = json.loads(path.read_text()) if path.exists() else {}
    vars_ = data.setdefault("environment", {}).setdefault("vars", None) or {}
    if remove: vars_.pop("COMPONENT_KC_DIR", None)
    else: vars_["COMPONENT_KC_DIR"] = str(ROOT)
    data["environment"]["vars"] = vars_
    path.write_text(json.dumps(data, indent=2))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version"); ap.add_argument("--uninstall", action="store_true")
    a = ap.parse_args()
    base = cfg_base()
    vs = [a.version] if a.version else versions(base)
    if not vs: sys.exit(f"Aucune config KiCad trouvée dans {base}. Lancez KiCad une fois, ou utilisez --version X.Y")
    for v in vs:
        d = base / v; d.mkdir(parents=True, exist_ok=True)
        for f in ("sym-lib-table", "fp-lib-table"):
            if (d / f).exists() and not (d / (f + ".bak")).exists(): shutil.copy(d / f, d / (f + ".bak"))
        update_table(d / "sym-lib-table", "sym_lib_table", "${COMPONENT_KC_DIR}/symbols/Component_KC.kicad_sym", a.uninstall)
        update_table(d / "fp-lib-table", "fp_lib_table", "${COMPONENT_KC_DIR}/footprints/Component_KC.pretty", a.uninstall)
        update_common(d / "kicad_common.json", a.uninstall)
        print(("Désinstallé de" if a.uninstall else "Installé dans"), d)
    print("Redémarrez KiCad.")
main()
