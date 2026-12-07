#!/bin/bash
set -euo pipefail
cd /project
mkdir -p "$HOME" dist
export QT_QPA_PLATFORM=offscreen
cmake -S . -B build-ci -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DDOCK_INCLUDE_DIR=/project/ci/dock-interface -DDOCK_PROXY_PACKAGE_VERSION="$PACKAGE_VERSION"
cmake --build build-ci --parallel 2
ctest --test-dir build-ci --output-on-failure
(cd build-ci && cpack -G DEB)
arch=$(dpkg --print-architecture)
package=$(find build-ci -maxdepth 1 -name '*.deb' -print -quit)
test -n "$package"
test "$(dpkg-deb -f "$package" Package)" = dock-proxy
test "$(dpkg-deb -f "$package" Architecture)" = "$arch"
test "$(dpkg-deb -f "$package" Version)" = "$PACKAGE_VERSION"
dpkg-deb -f "$package" Depends | grep -F 'dcc-proxy (>= 0.1.11)'
root=$(mktemp -d); trap 'rm -rf "$root"' EXIT
dpkg-deb -x "$package" "$root"
plugin="$root/usr/lib/dde-dock/plugins/libdock-proxy.so"
test -f "$plugin"
test -f "$root/usr/share/dde-dock/icons/dcc-setting/dock-proxy.svg"
python3 tests/test_panel.py build-ci/dock-proxy-panel-test "$plugin"
readelf -h "$plugin" | grep -F "$(if [ "$arch" = amd64 ]; then echo 'Advanced Micro Devices X86-64'; else echo AArch64; fi)"
python3 - "$plugin" <<'PY'
import re,subprocess,sys
symbols=subprocess.check_output(['readelf','--version-info',sys.argv[1]],text=True)
for prefix,limit in [('GLIBC',(2,28)),('GLIBCXX',(3,4,25))]:
 for value in re.findall(prefix+r'_([0-9]+(?:\.[0-9]+)+)',symbols):
  if tuple(map(int,value.split('.')))>limit: raise SystemExit('Incompatible '+prefix+'_'+value)
PY
asset_version="${PACKAGE_VERSION//\~/.}"
cp "$package" "dist/dock-proxy_${asset_version}_${arch}.deb"
(cd dist && sha256sum "dock-proxy_${asset_version}_${arch}.deb" > "SHA256SUMS-${arch}")
