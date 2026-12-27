#!/bin/bash
# Test selection and failure recovery without running VDR or sudo.
set +e; set +u; set +o pipefail
source "$(dirname "$0")/../tools/yavdr-qa.sh" || exit 1
WORK=$(mktemp -d) || exit 1
trap 'rm -rf -- "$WORK"' EXIT
fail(){ echo "QA_SHELL=FAIL $*" >&2; exit 1; }
mkdir -p "$WORK/pkg/DEBIAN"
cat > "$WORK/pkg/DEBIAN/control" <<CONTROL
Package: vdr-test-qa
Version: 1.2.3
Architecture: amd64
Maintainer: QA <qa@localhost>
Description: QA fixture
CONTROL
dpkg-deb --root-owner-group --build "$WORK/pkg" "$WORK/exact.deb" >/dev/null || fail "build fixture"
matches_package "$WORK/exact.deb" vdr-test-qa 1.2.3 amd64 || fail exact
! matches_package "$WORK/exact.deb" vdr-test-qa 1.2.4 amd64 || fail version
! matches_package "$WORK/exact.deb" vdr-test-qa 1.2.3 arm64 || fail architecture
! matches_package "$WORK/exact.deb" other 1.2.3 amd64 || fail package
[ "$(find_package "$WORK" vdr-test-qa 1.2.3 amd64)" = "$WORK/exact.deb" ] || fail select
cp "$WORK/exact.deb" "$WORK/duplicate.deb"
! find_package "$WORK" vdr-test-qa 1.2.3 amd64 || fail ambiguous
# Test the real identity verifier with a small Debian package and mocked database.
LIB="$WORK/installed/libvdr-test.so.14"
mkdir -p "$(dirname "$LIB")" "$WORK/pkg$(dirname "$LIB")"
printf 'plugin bytes' > "$LIB"
cp "$LIB" "$WORK/pkg$LIB"
dpkg-deb --root-owner-group --build "$WORK/pkg" "$WORK/identity.deb" >/dev/null || fail "build identity fixture"
VERSION=1.2.3 STATUS="install ok installed" ARCH=amd64
dpkg-query(){
    case "$*" in
        '-W -f=${Version} vdr-test-qa') echo "$VERSION" ;;
        '-W -f=${Status} vdr-test-qa') echo "$STATUS" ;;
        '-W -f=${Architecture} vdr-test-qa') echo "$ARCH" ;;
        '-L vdr-test-qa') printf '%s\n' "$LIB" ;;
        *) return 1 ;;
    esac
}
pkg-config(){ [ "$*" = "--variable=apiversion vdr" ] && echo 14; }
unset ABI
verify_installed "$WORK/identity.deb" vdr-test-qa test || fail identity
VERSION=1.2.4
! verify_installed "$WORK/identity.deb" vdr-test-qa test || fail "wrong version"
VERSION=1.2.3 STATUS="install ok unpacked"
! verify_installed "$WORK/identity.deb" vdr-test-qa test || fail "wrong status"
STATUS="install ok installed" ARCH=arm64
! verify_installed "$WORK/identity.deb" vdr-test-qa test || fail "wrong architecture"
ARCH=amd64 ABI=99
! verify_installed "$WORK/identity.deb" vdr-test-qa test || fail "wrong ABI"
unset ABI
printf 'modified bytes' > "$LIB"
! verify_installed "$WORK/identity.deb" vdr-test-qa test || fail "wrong bytes"
unset -f dpkg-query pkg-config

# Hash ordering must not govern Debian versions, even with an installed future stamp.
for LEGACY in 837084b30b22 ffffffffffff 999999999999; do
    V=$(qa_version 1.13.0 3df5235f8712 "1.13.0+qa.$LEGACY") || fail "qa version"
    dpkg --compare-versions "$V" gt "1.13.0+qa.$LEGACY" || fail "legacy ordering"
done
V1=$(qa_version '0.9.70~dev' ffffffffffff '') || fail "qa version 1"
V2=$(qa_version '0.9.70~dev' 000000000000 "$V1") || fail "qa version 2"
dpkg --compare-versions "$V2" gt "$V1" || fail "hash changed backwards"
FUTURE=1.13.0+qa.v99999999999999999999.ffffffffffff
V3=$(qa_version 1.13.0 000000000000 "$FUTURE") || fail "qa future"
dpkg --compare-versions "$V3" gt "$FUTURE" || fail "installed version floor"

# Persistent candidates: exact commit/ABI/architecture/recipe, hash and
# package metadata. A second request never invokes the build again.
QA_CACHE="$WORK/cache"
ABI=14
MP13=1
SHA=1234567890abcdef1234567890abcdef12345678
ARCH=$(dpkg --print-architecture)
git(){ [ "$*" = "-C mock rev-parse --verify HEAD" ] && echo "$SHA"; }
pkg-config(){ [ "$*" = "--modversion vdr" ] && echo 2.8.4; }
build(){
    local source=$1 name=$2 dir=$3 version
    printf 'build\n' >> "$WORK/build-calls"
    version=$(qa_version 1.2.3 "$SHA" '') || return 1
    mkdir -p "$dir/payload/DEBIAN"
    printf 'Package: %s\nVersion: %s\nArchitecture: %s\nMaintainer: QA <qa@localhost>\nDescription: fixture\n' \
        "$name" "$version" "$ARCH" > "$dir/payload/DEBIAN/control"
    dpkg-deb --root-owner-group --build "$dir/payload" "$dir/package.deb" >/dev/null || return 1
    printf '%s\n' "$dir/package.deb"
}
FIRST=$(build_candidate mock vdr-test-qa unused) || fail "cache build"
SECOND=$(build_candidate mock vdr-test-qa unused) || fail "cache reuse"
[ "$FIRST" = "$SECOND" ] && [ "$(wc -l < "$WORK/build-calls")" = 1 ] || fail "redundant build"
printf 'tamper' >> "$FIRST"
THIRD=$(build_candidate mock vdr-test-qa unused) || fail "rebuild corrupt candidate"
[ "$THIRD" != "$FIRST" ] && [ "$(wc -l < "$WORK/build-calls")" = 2 ] || fail "corrupt reused"
ABI=15
FOURTH=$(build_candidate mock vdr-test-qa unused) || fail "new ABI"
[ "$FOURTH" != "$THIRD" ] && [ "$(wc -l < "$WORK/build-calls")" = 3 ] || fail "wrong ABI reused"
MP13=0
FIFTH=$(build_candidate mock vdr-test-qa unused) || fail "new recipe"
[ "$FIFTH" != "$FOURTH" ] && [ "$(wc -l < "$WORK/build-calls")" = 4 ] || fail "wrong recipe reused"
unset -f git pkg-config build
unset QA_CACHE MP13 ABI
echo "MP13_PACKAGE_REUSE=PASS"

VVDEB=new-vv OSDDEB=new-osd OLD_VV=old-vv OLD_OSD=old-osd ACC=unused
calls=()
sudo(){
    calls+=("$*")
    [ "$*" != "dpkg -i new-vv new-osd" ]
}
systemctl(){ return 1; }  # service stopped
wait_vdr(){ return 0; }
verify_installed(){ return 0; }
! transaction || fail "failed installation accepted"
[[ " ${calls[*]} " == *" dpkg -i old-vv old-osd "* ]] || fail "rollback was not executed"
[[ " ${calls[*]} " == *" systemctl start vdr "* ]] || fail "service was not restored"
echo "QA_SHELL=PASS"
