#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
# SPDX-License-Identifier: CC0-1.0
#
# Refreshes the translation template (po/bigscreen-clean.pot) from the source and the distribution
# profiles, and brings each translation (po/LANG/bigscreen-clean.po) up to date with it. Needs gettext's
# tools and Python.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# The profiles' services' names and descriptions, and the TV apps' descriptions, which Plan.qml
# translates with this context
python3 - data/profiles/*.json > "$work/profiles.cpp" <<'PY'
import json, sys
seen = set()
for path in sys.argv[1:]:
    profile = json.load(open(path))
    texts = [s.get(k) for s in profile.get("services", []) for k in ("title", "description")]
    texts += [a.get("description") for a in profile.get("tvAppInstalls", [])]
    for text in texts:
        if text and text not in seen:
            seen.add(text)
            print(f"// {path}")
            print(f"i18nc(\"@info from the distribution profile\", {json.dumps(text)});")
PY
xgettext --from-code=UTF-8 -C --kde --package-name=bigscreen-clean -ci18n \
    -ki18n:1 -ki18nc:1c,2 -ki18np:1,2 -ki18ncp:1c,2,3 -kki18n:1 -kki18nc:1c,2 -kI18N_NOOP:1 -kI18NC_NOOP:1c,2 \
    -o po/bigscreen-clean.pot $(find app helper -name '*.cpp' -o -name '*.h' -o -name '*.qml' | sort) "$work/profiles.cpp"
sed -i "s|$work/profiles.cpp|data/profiles|" po/bigscreen-clean.pot
for po in po/*/bigscreen-clean.po; do
    [ -e "$po" ] || continue
    msgmerge --quiet --update --backup=none --no-fuzzy-matching "$po" po/bigscreen-clean.pot
    msgattrib --no-obsolete -o "$po" "$po"
done
