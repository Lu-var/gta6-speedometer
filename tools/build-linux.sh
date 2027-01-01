#!/bin/sh
# Builds and smoke-tests the Linux PengVIn mod.
set -eu
cd "$(dirname "$0")/.."
out=${OUT:-build-linux}
mkdir -p "$out/speedometer"
flags="-std=c++20 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-maybe-uninitialized -Isrc -isystem third_party/pengvin-mod"
rm -f "$out"/*.o "$out"/linux_test "$out"/speedometer/libspeedometer.so
jobs=
for f in src/core/*.cpp src/linux/*.cpp src/game/gauge_render.cpp src/game/hookset.cpp \
  src/game/image.cpp src/game/minimap_driver.cpp src/game/mod.cpp src/game/player_vehicle.cpp \
  src/game/road_limit.cpp src/game/ring_hud.cpp src/phone/*.cpp; do
  # shellcheck disable=SC2086
  g++ $flags -fPIC -fvisibility=hidden -c "$f" -o "$out/$(basename "$f" .cpp).o" &
  jobs="$jobs $!"
done
failed=0
for j in $jobs; do wait "$j" || failed=1; done
[ "$failed" = 0 ] || exit 1
# shellcheck disable=SC2086
g++ -shared -static-libstdc++ -static-libgcc -Wl,-z,defs -Wl,-z,now -Wl,--exclude-libs,ALL -s \
  "$out"/*.o -o "$out/speedometer/libspeedometer.so"
g++ $flags tests/linux_test.cpp -ldl -o "$out/linux_test"
cp linux/mod.toml LICENSE THIRD_PARTY_NOTICES.txt "$out/speedometer/"
cp third_party/pengvin-mod/LICENSE "$out/speedometer/PENGVIN-SDK-LICENSE.txt"
"$out/linux_test" "$out/speedometer/libspeedometer.so"
