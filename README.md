# Component_KC

Bibliothèque KiCad personnelle : symboles, empreintes, modèles 3D, BOM et docs des composants commandés chez Digi-Key.

## Structure
- `bom/bom.csv` : facture (réf Digi-Key, quantités, statut `OK` / `À vérifier`)
- `bom/components.json` : correspondance composant → symbole/empreinte KiCad (source de la génération)
- `symbols/Component_KC.kicad_sym`, `footprints/Component_KC.pretty/`, `3dmodels/Component_KC.3dshapes/`
- `docs/datasheets/` : datasheets (à ajouter), `hardware/` : vos projets KiCad
- `scripts/build_libs.py` : régénère les libs depuis les dépôts officiels KiCad (tag 9.0.0)
- `scripts/install_kicad.sh|.py` : installe dans KiCad

## Installation dans KiCad
```bash
git clone https://github.com/TakDai/Component_KC && cd Component_KC
./scripts/install_kicad.sh            # toutes les versions KiCad détectées
./scripts/install_kicad.sh --version 10.0
./scripts/install_kicad.sh --uninstall
```
Windows : `python scripts\install_kicad.py`. Redémarrez KiCad ensuite. Le script enregistre la bibliothèque `Component_KC` (symboles + empreintes) et la variable `COMPONENT_KC_DIR` pour les modèles 3D.

## Mise à jour
Éditez `bom/components.json` puis `python3 scripts/build_libs.py`.

## À compléter
Les lignes `À vérifier` de la BOM n'ont pas pu être identifiées automatiquement (référence fabricant inconnue) : vérifiez-les sur Digi-Key. Les empreintes des potentiomètres PDB181, jacks RCJ et supports DIP sont des approximations à valider avec la datasheet.

## KiCad 10
Le script détecte automatiquement `10.0` (ou crée sa config si absente). Les symboles/empreintes 9.0 s'ouvrent dans KiCad 10.

## Empreintes Digi-Key / Mouser
Digi-Key et Mouser fournissent leurs modèles via Ultra Librarian / SnapMagic (compte requis, pas d'API publique de téléchargement). Workflow : télécharger le zip (format KiCad) depuis la page produit, le déposer dans `vendor/`, puis :
```bash
python3 scripts/import_vendor.py
```
Les `.kicad_mod`, `.kicad_sym`, `.step`/`.wrl` sont ajoutés à `Component_KC`.

## Ajouter un composant en une commande
```bash
pip install easyeda2kicad
python3 scripts/add_part.py C123456 --digikey XXX-ND --qty 4 --desc "Description"
```
Le numéro LCSC se trouve sur https://lcsc.com ou https://jlcpcb.com/parts (recherche par référence fabricant). Symbole, empreinte et 3D sont ajoutés à `Component_KC` et à la BOM.

## Windows (double-clic)
1. Sur GitHub : **Code → Download ZIP**, décompressez (par ex. dans `Documents`).
2. Double-cliquez sur `install_windows.bat` (installe Python si besoin + la lib dans KiCad).
3. Pour ajouter un composant : ouvrez une invite dans le dossier et tapez `add_part.bat C123456`.
