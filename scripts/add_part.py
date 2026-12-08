#!/usr/bin/env python3
"""Ajoute un composant au catalogue Component_KC à partir de son numéro LCSC (ex: C123456).
Usage: python3 scripts/add_part.py C123456 [C12345 ...] [--digikey XXX-ND --qty 5 --desc "NE555P"]
Nécessite: pip install easyeda2kicad. Télécharge symbole + empreinte + 3D (sans compte),
les fusionne dans Component_KC et ajoute une ligne à bom/bom.csv."""
import argparse, csv, pathlib, subprocess, sys, tempfile, zipfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
ap = argparse.ArgumentParser()
ap.add_argument("lcsc", nargs="+"); ap.add_argument("--digikey", default="")
ap.add_argument("--qty", default="1"); ap.add_argument("--desc", default="")
a = ap.parse_args()
for c in a.lcsc:
    with tempfile.TemporaryDirectory() as t:
        r = subprocess.run([sys.executable, "-m", "easyeda2kicad", "--full", f"--lcsc_id={c}", f"--output={t}/lib", "--overwrite"])
        if r.returncode: print(f"Échec pour {c}"); continue
        zp = ROOT / "vendor" / f"{c}.zip"
        with zipfile.ZipFile(zp, "w") as z:
            for f in pathlib.Path(t).rglob("*"):
                if f.is_file(): z.write(f, f.relative_to(t))
    with open(ROOT / "bom/bom.csv", "a", newline="") as f:
        csv.writer(f).writerow([a.digikey, a.qty, "", c, a.desc or c, "LCSC " + c])
subprocess.run([sys.executable, str(ROOT / "scripts/import_vendor.py")])
