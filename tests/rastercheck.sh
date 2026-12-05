#!/bin/sh
# The profiler raster's fields are spelled by what they mean, except in
# the frozen copies.
#
#   ./tests/rastercheck.sh
#
# A raster's kind, value slot, pending mark and carried sum were
# recovered as unk1, unk2, unk7 and unk10, and the frozen copies under
# tests/ still spell them that way -- so profiler.h keeps those
# spellings alive as a second name for the same storage. That is for
# the frozen copies alone: a union member resolves anywhere, so without
# a check the engine's own code can quietly go back to the numbered
# names, and a reader who meets unk2 has no way to tell a count from a
# time.
#
# The field names belong to a dozen unrelated structs as well, so this
# matches on how a raster is reached rather than on the bare name: an
# element of a rasters array, a raster pointer, one of the PRO_ rasters
# by name, or the names table. The two globals are unambiguous and are
# matched outright.

set -e
cd "$(dirname "$0")/.."

python3 - <<'PY'
import os
import re
import sys

LEGACY = r'unk1|unk2|unk7|unk10|unk3s2'
PATTERNS = [
    # a raster reached as an array element, a pointer, or by its name
    re.compile(r'\brasters\s*\[[^\]]*\]\s*\.\s*(' + LEGACY + r')\b'),
    re.compile(r'\b(?:raster|scan|head|start)\s*->\s*(' + LEGACY + r')\b'),
    re.compile(r'\bPRO_[A-Za-z_]\w*\s*\.\s*(' + LEGACY + r')\b'),
    re.compile(r'\b(?:rasterNames|names)\s*\[[^\]]*\]\s*\.\s*(unk1)\b'),
    # the group's own raster, and the two globals
    re.compile(r'\b(unkRaster1|unknownRaster)\b'),
    re.compile(r'\b(pointsToUnkRaster_dword_98F944)\b'),
    re.compile(r'\b(rastersUnkTimeFloats_dbl_990B58)\b'),
]

# Where the numbered spellings are allowed to live: the frozen copies,
# and profiler.h and d3drender.h, which declare them.
def skip(path):
    base = os.path.basename(path)
    return (base.startswith('baseline_')
            or base in ('profiler.h', 'd3drender.h')
            or 'thirdparty' in path)

bad = []
for root, dirs, files in os.walk('.'):
    dirs[:] = [d for d in dirs if d not in ('.git', 'thirdparty', 'build')]
    for name in files:
        if not name.endswith(('.c', '.h')):
            continue
        path = os.path.join(root, name)
        if skip(path):
            continue
        with open(path, encoding='latin-1') as f:
            for n, line in enumerate(f, 1):
                if line.lstrip().startswith(('//', '*', '/*')):
                    continue
                for pat in PATTERNS:
                    m = pat.search(line)
                    if m:
                        bad.append((path, n, m.group(1), line.strip()))
                        break

if bad:
    print('the profiler raster read by a numbered field name:')
    for path, n, what, line in bad:
        print('  %s:%d  %s' % (path, n, what))
        print('      %s' % line)
    print('')
    print('Those spellings are for the frozen copies under tests/.')
    print('Use kind, valueFloat/valueInt/valueText, pending,')
    print('lastSumTime, category, PRO_AfterUserRasters,')
    print('PRO_CurrSubgroup or PRO_rasterSmoothedTicks.')
    sys.exit(1)

print('rasters: fields spelled by meaning outside the frozen copies')
PY
