#!/bin/sh
# À lancer depuis la racine du projet après compilation de ./ocsh.
set -eu

if [ ! -x ./ocsh ]; then
    echo "Erreur : compilez d'abord ocsh."
    exit 1
fi

for script in tests/vars.ocsh tests/loops.ocsh tests/pipes.ocsh tests/demo.ocsh
do
    echo "===== $script ====="
    ./ocsh "$script"
done

echo "Tests terminés. Vérifiez les sorties affichées ci-dessus."
