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
