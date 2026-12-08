#!/usr/bin/env bash
# Installe Component_KC dans KiCad (Linux/macOS). Options: --version 9.0 | --uninstall
set -e
cd "$(dirname "$0")/.."
python3 scripts/install_kicad.py "$@"
