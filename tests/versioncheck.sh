#!/bin/sh
# The engine's version is one number, in two files that have to agree.
#
#   ./tests/versioncheck.sh
#
# version.h is where it lives: the banner at the top of the log, the
# line in the performance overlay and the name of what publish.sh and
# publish.ps1 package all come from there.
#
# irisEng.rc carries it a second time, in the VERSIONINFO that Windows
# shows in a file's properties. The resource compiler is not asked to
# read version.h for it -- so nothing but this stops the two drifting,
# and they had: the resource said 1.0.0.0 while the engine said 0.1.0.
#
# The resource's version has four parts to the header's three. The
# fourth is a build number nothing here sets, so it is required to be
# nought rather than compared.

set -e
cd "$(dirname "$0")/.."

python3 - <<'PY'
import re
import sys

header = open('version.h', encoding='utf-8').read()
rc = open('irisEng.rc', encoding='utf-8', errors='replace').read()

want = []
for part in ('MAJOR', 'MINOR', 'PATCH'):
    m = re.search(r'^#define IRISENG_VERSION_%s\s+(\d+)\s*$' % part,
                  header, re.M)
    if not m:
        print('  FAIL version.h has no IRISENG_VERSION_%s' % part)
        sys.exit(1)
    want.append(m.group(1))

version = '.'.join(want)
print('-- version.h says %s' % version)

bad = 0
# FILEVERSION and PRODUCTVERSION, as four comma-separated numbers.
for key in ('FILEVERSION', 'PRODUCTVERSION'):
    m = re.search(r'^\s*%s\s+(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)'
                  % key, rc, re.M)
    if not m:
        print('  FAIL irisEng.rc has no %s' % key)
        bad += 1
        continue
    got = list(m.groups())
    if got[:3] != want:
        print('  FAIL irisEng.rc %s is %s and version.h says %s'
              % (key, ','.join(got), version))
        bad += 1
    elif got[3] != '0':
        print('  FAIL irisEng.rc %s has a build number of %s, and nothing '
              'here sets one' % (key, got[3]))
        bad += 1
    else:
        print('-- %s agrees' % key)

# The same two as strings, which is what a properties dialog shows.
for key in ('FileVersion', 'ProductVersion'):
    m = re.search(r'VALUE\s+"%s"\s*,\s*"([^"]*)"' % key, rc)
    if not m:
        print('  FAIL irisEng.rc has no %s string' % key)
        bad += 1
        continue
    got = m.group(1)
    if got != version + '.0':
        print('  FAIL irisEng.rc %s is "%s" and version.h says "%s.0"'
              % (key, got, version))
        bad += 1
    else:
        print('-- the %s string agrees' % key)

if bad:
    print('  %d failure(s): version.h is the one to change, and the '
          'resource follows it' % bad)
    sys.exit(1)
print('  the version is one number')
PY
