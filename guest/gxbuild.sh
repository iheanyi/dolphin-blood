#!/bin/sh
# Builds guest/gxtest.dol and libogc's GX samples. Usage: guest/gxbuild.sh [SCENES [ONLY]]
# With ONLY, builds guest/gxone.dol, which runs that scene and dumps its images.
set -e
cd "$(dirname "$0")"
OUT=gxtest; [ -n "$2" ] && OUT=gxone
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
cp -r /g/gxtest /tmp/gxtest; make -C /tmp/gxtest CFLAGS="-O2 -DGEKKO -mogc -mcpu=750 -meabi -mhard-float -DSCENES='"${1:-400}${2:+ -DONLY=$2}"' -I/opt/devkitpro/libogc/include" 2>&1 | grep -iE "error|warning: impl" || true
cp /tmp/gxtest/*.dol /g/'"$OUT"'.dol
[ '"$OUT"' = gxtest ] || exit 0
for p in triangle acube gxSprites neheGX/lesson06 texturetest; do
  n=${p##*/}; d=/tmp/$n; [ -d $DEVKITPRO/examples/gamecube/graphics/gx/$p ] || { echo "no $p"; continue; }
  cp -r $DEVKITPRO/examples/gamecube/graphics/gx/$p $d; make -C $d >/dev/null 2>&1 && cp $d/*.dol /g/$n.dol || echo "failed $p"
done'
ls -la *.dol
