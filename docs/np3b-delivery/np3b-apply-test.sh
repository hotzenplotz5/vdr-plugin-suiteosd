#!/usr/bin/env bash
set +e
set +u
set +o pipefail
(
source "$(dirname -- "${BASH_SOURCE[0]}")/np3b-common.sh" || exit 1
rm -f -- "$NP3B_DIR/test-passed.env" || exit 1
repo "$CORE_DIR" work/public-metadata-artwork || exit 1
repo "$OSD_DIR" work/mediaplayer-library || exit 1
c=$(patch_state "$CORE_DIR" "$NP3B_DIR/np3b-core-warnings.patch") || exit 1
o=$(patch_state "$OSD_DIR" "$NP3B_DIR/np3b-suiteosd.patch") || exit 1
# Only the corrective Core patch, never the original NP.3b patch.
if [ "$c" = apply ]; then git -C "$CORE_DIR" apply "$NP3B_DIR/np3b-core-warnings.patch" || exit 1; fi
if [ "$o" = apply ]; then git -C "$OSD_DIR" apply "$NP3B_DIR/np3b-suiteosd.patch" || exit 1; fi
verify_manifest "$CORE_DIR" "$NP3B_DIR/core-post.tsv" || exit 1
verify_manifest "$OSD_DIR" "$NP3B_DIR/osd-post.tsv" || exit 1
git -C "$CORE_DIR" diff --check HEAD || exit 1
git -C "$OSD_DIR" diff --check HEAD || exit 1
run() { printf '\n=== %s ===\n' "$*"; "$@" || { die "Test/Build: $*"; return 1; }; }
cd "$CORE_DIR" || exit 1
for target in test-public-recording-collection-api test-public-recording-genre-api \
    test-public-recording-collection-projection test-public-recording-collection-security \
    test-public-recording-identity-repository test-public-recording-playback-target-resolver \
    test-genre-browser-controller test-daemon-runtime-modularity; do
    run make "$target" BUILD_DIR="$CORE_DIR/.build/np3b" OBJECT_CACHE_DIR="$CORE_DIR/.build/obj" || exit 1
done
run python3 tools/check_public_v1_openapi.py || exit 1
run python3 -m unittest discover -s tools/tests -p test_public_v1_openapi.py || exit 1
run python3 tools/tests/test_public_recording_collection_cache_wiring.py || exit 1
cd "$OSD_DIR" || exit 1
for target in check-navigation check-artwork check-epg-timeline check-logos check-recording-browser \
    check-photo-gallery check-photo-carousel check-settings-navigation check-core-admin-navigation \
    check-core-admin-http check-skin-registration check-detail-model check-music-home; do
    run make "$target" || exit 1
done
fixture=$(mktemp -d /tmp/np3b-video.XXXXXXXX) || exit 1
trap 'rm -rf -- "$fixture"' EXIT
mkdir "$fixture/media" || exit 1
run c++ -std=c++17 -Wall -Wextra -pedantic -pthread -o "$fixture/video-browser-test" tests/video-browser.cpp || exit 1
run "$fixture/video-browser-test" "$fixture/media" || exit 1
run make -j2 || exit 1
# The official daemon-only installer needs a clean SHA. To avoid a false
# provenance marker, commit ONLY the already requested NP.3b Core files
# locally after tests; no push, merge, checkout or stash.
cd "$CORE_DIR" || exit 1
mapfile -t paths < <(cut -f2 "$NP3B_DIR/core-post.tsv")
while IFS= read -r path; do
    [ -z "$path" ] && continue
    printf '%s\n' "${paths[@]}" | grep -Fxq -- "$path" || { die "Fremde Core-Aenderung: $path"; exit 1; }
done < <(git diff --name-only HEAD)
git add -- "${paths[@]}" || exit 1
if ! git diff --cached --quiet; then
    git commit -m "NP.3b: compact recording native match and warning cleanup" || exit 1
fi
git diff --quiet HEAD || exit 1
sha=$(git rev-parse HEAD) || exit 1
run python3 tools/install_daemon.py build --sha "$sha" || exit 1
candidate="$CORE_DIR/.build/daemon-installer/$sha/vdr-suite-daemon"
[ -x "$candidate" ] && [ -f "$OSD_DIR/libvdr-suiteosd.so" ] || exit 1
verify_manifest "$CORE_DIR" "$NP3B_DIR/core-post.tsv" || exit 1
verify_manifest "$OSD_DIR" "$NP3B_DIR/osd-post.tsv" || exit 1
core_f=$(fingerprint "$CORE_DIR") || exit 1
osd_f=$(fingerprint "$OSD_DIR") || exit 1
core_hash=$(sha256sum "$candidate" | cut -d' ' -f1)
osd_hash=$(sha256sum "$OSD_DIR/libvdr-suiteosd.so" | cut -d' ' -f1)
printf '%s\n' "$sha" "$core_f" "$osd_f" "$core_hash" "$osd_hash" > "$NP3B_DIR/test-passed.env" || exit 1
echo "ERGEBNIS=NP3B_TESTS_UND_BUILD_PASS"
echo "CORE_SHA=$sha"
echo "INSTALLATION=NEIN"
echo "VDR_NEUSTART=NEIN"
echo "CORE_NEUSTART=NEIN"
)
