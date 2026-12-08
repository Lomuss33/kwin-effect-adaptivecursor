#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

set -euo pipefail

podir=${podir:-po}
EXTRACTRC=${EXTRACTRC:-extractrc}
XGETTEXT=${XGETTEXT:-xgettext}

mkdir -p "$podir"

rc_file="rc.cpp"
trap 'rm -f "$rc_file"' EXIT
: > "$rc_file"

mapfile -t ui_files < <(find src -type f -name '*.ui' | LC_ALL=C sort)
if (( ${#ui_files[@]} > 0 )); then
    if command -v "$EXTRACTRC" >/dev/null 2>&1; then
        "$EXTRACTRC" "${ui_files[@]}" >> "$rc_file"
    else
        python3 - "${ui_files[@]}" >> "$rc_file" <<'PY'
import sys
import xml.etree.ElementTree as ET


def escape_c(text: str) -> str:
    return (
        text.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\r", "\\r")
        .replace("\n", "\\n")
        .replace("\t", "\\t")
    )


for path in sys.argv[1:]:
    tree = ET.parse(path)
    root = tree.getroot()
    for elem in root.iter("string"):
        if elem.attrib.get("notr") == "true":
            continue
        text = "".join(elem.itertext())
        if not text:
            continue
        comment = elem.attrib.get("comment") or elem.attrib.get("disambiguation")
        print(f"// i18n: file: {path}")
        if comment:
            print(f'i18nc("{escape_c(comment)}", "{escape_c(text)}");')
        else:
            print(f'i18n("{escape_c(text)}");')
PY
    fi
fi

mapfile -t cpp_files < <(find src -type f \( -name '*.cpp' -o -name '*.h' \) | LC_ALL=C sort)

xgettext_inputs=()
if [[ -s "$rc_file" ]]; then
    xgettext_inputs+=("$rc_file")
fi
xgettext_inputs+=("${cpp_files[@]}")

extra_xgettext_args=()
if $XGETTEXT --help 2>&1 | grep -q -- '--no-git'; then
    extra_xgettext_args+=(--no-git)
fi

$XGETTEXT \
    "${extra_xgettext_args[@]}" \
    --language=C++ \
    --add-comments=i18n \
    -ki18n:1 \
    -ki18nc:1c,2 \
    -ki18np:1,2 \
    -ki18ncp:1c,2,3 \
    -ktr:1 \
    -ktr:1,2c \
    --package-name=kwin-effect-adaptivecursor \
    --msgid-bugs-address=https://github.com/Lomuss33/kwin-effect-adaptivecursor/issues \
    --copyright-holder="Lovro Music" \
    --from-code=UTF-8 \
    -o "$podir/kwin_effect_adaptivecursor.pot" \
    "${xgettext_inputs[@]}"
