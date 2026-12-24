#!/usr/bin/env bash

set -euo pipefail

if [ ! -d lang/po ]
then
    if [ -d ../lang/po ]
    then
        cd ..
    else
        echo "Error: Could not find lang/po subdirectory."
        exit 1
    fi
fi


echo "> Extracting strings from C++ code"
cpp_sources=$(mktemp)
trap 'rm -f "$cpp_sources"' EXIT
git ls-files -- 'src/*.cpp' 'src/*.h' ':!:src/third-party/*' ':!:src/lua/*' > "$cpp_sources"
if ! xgettext --default-domain="cataclysm-dda" \
         --add-comments="~" \
         --sort-by-file \
         --output="lang/po/base.pot" \
         --keyword="_" \
         --keyword="_fmt" \
         --keyword="pgettext:1c,2" \
         --keyword="n_gettext:1,2" \
         --keyword="npgettext:1c,2,3" \
         --keyword="translate_marker" \
         --keyword="translate_marker_context:1c,2" \
         --keyword="to_translation:1,1t" \
         --keyword="to_translation:1c,2,2t" \
         --keyword="pl_translation:1,2,2t" \
         --keyword="pl_translation:1c,2,3,3t" \
         --from-code="UTF-8" \
         --files-from="$cpp_sources"
then
    echo "Error in extracting strings from C++ code. Aborting."
    exit 1
fi
rm -f "$cpp_sources"
trap - EXIT

echo "> Extracting strings from Lua"
lua_sources=()
while IFS= read -r -d '' lua_source; do
    lua_sources+=("$lua_source")
done < <(git ls-files -z -- \
    'data/core/*.lua' 'data/json/*.data.lua' 'data/lua/*.lua' 'data/mods/*.lua' \
    ':!:data/lua/types/*' ':!:data/lua/reference/*' \
    ':!:data/lua/templates/*' ':!:data/mods/TEST_DATA/*' \
    ':!:data/mods/Standard_Combat_Tests/*' \
    ':!:data/core/sentinels.data.lua' \
    ':!:data/json/debug/*' \
    ':!:data/json/furniture_and_terrain/terrain-regional-pseudo.data.lua' \
    ':!:data/json/furniture_and_terrain/furniture-regional-pseudo.data.lua' \
    ':!:data/json/items/tool/debug_tools.data.lua' \
    ':!:data/json/npcs/BG_traits.data.lua' \
    ':!:data/json/npcs/TALK_TEST.data.lua' \
    ':!:data/mods/aftershock_exoplanet/npcs/Backgrounds/BG_traits_afs.data.lua' \
    ':!:data/mods/aftershock_exoplanet/npcs/cyborg_npcs/backgrounds/bg_traits_cyborg.data.lua' \
    ':!:data/mods/Magiclysm/Spells/debug.data.lua' \
    ':!:data/mods/dda/generic_items/debug/teleportation.lua' \
    ':!:data/mods/dda/inherited_items/items/tool/debug_tools.lua')
if [ -n "${lua_sources[*]-}" ]; then
    lua_template=$(mktemp)
    base_norm=$(mktemp)
    lua_norm=$(mktemp)
    trap 'rm -f "$lua_template" "$base_norm" "$lua_norm"' EXIT
    if ! python3 tools/lua_api/extract_translations.py \
        "${lua_sources[@]}" --output "$lua_template"; then
        echo "Error in extracting strings from Lua. Aborting."
        exit 1
    fi
    if ! msgcat --no-wrap lang/po/base.pot --output="$base_norm" || \
       ! msgcat --no-wrap "$lua_template" --output="$lua_norm" || \
       ! python3 - "$base_norm" "$lua_norm" <<'PY'
from pathlib import Path
import sys

def split_blocks(text):
    return text.split("\n\n")

def parse_key_and_plural(block):
    msgctxt = None
    msgid = None
    msgid_plural = None
    for line in block.splitlines():
        if line.startswith("msgctxt "):
            msgctxt = line[len("msgctxt "):]
        elif line.startswith("msgid "):
            msgid = line[len("msgid "):]
        elif line.startswith("msgid_plural "):
            msgid_plural = line[len("msgid_plural "):]
    if msgid is None or msgid == '""':
        return None, None
    return (msgctxt or "", msgid), msgid_plural

def promote_block(block, plural_lit):
    out = []
    for line in block.splitlines():
        if line.startswith("msgstr "):
            out.append(f"msgid_plural {plural_lit}")
            out.append('msgstr[0] ""')
            out.append('msgstr[1] ""')
        else:
            out.append(line)
    return "\n".join(out)

p1, p2 = Path(sys.argv[1]), Path(sys.argv[2])
b1 = split_blocks(p1.read_text(encoding="utf-8"))
b2 = split_blocks(p2.read_text(encoding="utf-8"))
plurals = {}
for blocks in (b1, b2):
    for blk in blocks:
        key, pl = parse_key_and_plural(blk)
        if key is not None and pl is not None and key not in plurals:
            plurals[key] = pl

def apply_plurals(blocks):
    updated = []
    for blk in blocks:
        key, pl = parse_key_and_plural(blk)
        if key is not None and pl is None and key in plurals:
            updated.append(promote_block(blk, plurals[key]))
        else:
            updated.append(blk)
    return "\n\n".join(updated)

p1.write_text(apply_plurals(b1), encoding="utf-8")
p2.write_text(apply_plurals(b2), encoding="utf-8")
PY
    then
        echo "Error in reconciling plural Lua translation strings. Aborting."
        exit 1
    fi
    if ! msgcat --use-first --sort-by-file "$base_norm" \
        "$lua_norm" --output="$lua_template"; then
        echo "Error in merging Lua translation strings. Aborting."
        exit 1
    fi
    mv "$lua_template" lang/po/base.pot
    rm -f "$base_norm" "$lua_norm"
    trap - EXIT
fi

package="cataclysm-dda"
version=$(grep '^VERSION *= *' Makefile | tr -d [:space:] | cut -f 2 -d '=')

echo "> Extracting strings from JSON"
if ! lang/extract_json_strings.py \
        -i data \
        -i data/json \
        -i data/mods \
        -i data/mods/DinoMod \
        -i data/mods/My_Sweet_Cataclysm \
        -i data/mods/translate-dialogue \
        -i data/mods/CrazyCataclysm \
        -i data/mods/TropiCataclysm \
        -i data/mods/MA \
        -i data/mods/desert_region \
        -i data/mods/railroads \
        -i data/mods/Limb_WIP \
        -x data/mods/TEST_DATA \
        -x data/mods/Standard_Combat_Tests \
        -x data/json/debug \
        -X data/raw/color_templates/no_bright_background.json \
        -n "$package $version" \
        -r lang/po/base.pot
then
    echo "Error in extracting strings from JSON. Aborting."
    exit 1
fi

echo "> Unification of translation template"
if ! msguniq -o lang/po/cataclysm-dda.pot lang/po/base.pot; then
    echo "Error in merging translation templates. Aborting."
    exit 1
fi
rm -f lang/po/base.pot
sed -i "/^#\. #-#-#-#-#  [a-zA-Z0-9(). -]*#-#-#-#-#$/d" lang/po/cataclysm-dda.pot

# convert line endings to unix
os="$(uname -s)"
if (! [ "${os##CYGWIN*}" ]) || (! [ "${os##MINGW*}" ])
then
    echo "> Converting line endings to Unix"
    if ! sed -i -e 's/\r$//' lang/po/cataclysm-dda.pot
    then
        echo "Line ending conversion failed. Aborting."
        exit 1
    fi
fi

# Final compilation check
echo "> Testing to compile translation template"
if ! msgfmt -c -o /dev/null lang/po/cataclysm-dda.pot
then
    echo "Translation template cannot be compiled. Aborting."
    exit 1
fi

# Check for broken Unicode symbols
echo "> Checking for wrong Unicode symbols"
if ! lang/unicode_check.py lang/po/cataclysm-dda.pot
then
    echo "Updated pot file contain broken Unicode symbols. Aborting."
    exit 1
fi

echo "ALL DONE!"
