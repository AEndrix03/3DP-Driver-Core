#!/usr/bin/env bash
# Versione da scrivere nell'eseguibile: il tag per una release, altrimenti git describe (es. v0.1.0-3-g578f76d).
# Senza --dirty: in CI l'albero e' pulito, e su Windows la git di MSYS2 scambia i fine riga convertiti per modifiche.
set -euo pipefail
if [ "${GITHUB_REF_TYPE:-}" = "tag" ]; then
    echo "$GITHUB_REF_NAME"
else
    git -C "$(dirname "$0")/.." describe --tags --always
fi
