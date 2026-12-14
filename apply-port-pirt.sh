#!/bin/sh
# Run from the root of Star1xr/sourceeng-advanced at origin/main (36a4d929), clean tree.
# pirt vendors ivp/ as normal files, zort has it as the nillerusr/source-physics submodule,
# so the submodule is removed first and the patch then adds ivp/ as regular files.
set -e
PATCH="${1:-port-pirt-full.patch}"
git submodule deinit -f ivp 2>/dev/null || true
git rm -rf ivp
rm -rf .git/modules/ivp
git apply --binary --whitespace=nowarn "$PATCH"
git add -A
echo "Applied. Review with: git status --short | head ; then commit."
