#!/usr/bin/env bash
set +e
set +u
set +o pipefail
(
source "$(dirname -- "${BASH_SOURCE[0]}")/np3b-common.sh" || exit 1
[ "$(id -u)" = 0 ] || { die "Installation als root ausfuehren"; exit 1; }
repo "$CORE_DIR" work/public-metadata-artwork || exit 1
repo "$OSD_DIR" work/mediaplayer-library || exit 1
[ -f "$NP3B_DIR/test-passed.env" ] || { die "Erst np3b-apply-test.sh erfolgreich ausfuehren"; exit 1; }
mapfile -t tested < "$NP3B_DIR/test-passed.env"
[ "${#tested[@]}" = 5 ] || exit 1
sha="${tested[0]}"
[[ "$sha" =~ ^[0-9a-f]{40}$ ]] || exit 1
[ "$(git -C "$CORE_DIR" rev-parse HEAD)" = "$sha" ] || exit 1
[ "$(fingerprint "$CORE_DIR")" = "${tested[1]}" ] || exit 1
[ "$(fingerprint "$OSD_DIR")" = "${tested[2]}" ] || exit 1
verify_manifest "$CORE_DIR" "$NP3B_DIR/core-post.tsv" || exit 1
verify_manifest "$OSD_DIR" "$NP3B_DIR/osd-post.tsv" || exit 1
candidate="$CORE_DIR/.build/daemon-installer/$sha/vdr-suite-daemon"
printf '%s  %s\n' "${tested[3]}" "$candidate" "${tested[4]}" "$OSD_DIR/libvdr-suiteosd.so" | sha256sum -c || exit 1
systemctl is-active --quiet vdr && systemctl is-active --quiet vdr-suite-daemon || exit 1
pid=$(systemctl show -p MainPID --value vdr)
api=$(pkg-config --variable=apiversion vdr) || exit 1
[[ "$api" =~ ^[0-9]+$ ]] || exit 1
plugin="/usr/lib/vdr/plugins/libvdr-suiteosd.so.$api"
[ -f "$plugin" ] && [ ! -L "$plugin" ] && grep -Fq " $plugin" "/proc/$pid/maps" || { die "Aktiver SuiteOSD-Pluginpfad nicht bestaetigt"; exit 1; }
backup=$(mktemp -d /var/backups/np3b.XXXXXXXX) || exit 1
chmod 700 "$backup" || exit 1
cp -a -- "$plugin" "$backup/previous-suiteosd.so" || exit 1
sha256sum "$backup/previous-suiteosd.so" > "$backup/previous-suiteosd.sha256"
pkgmode=no
owner=$(dpkg-query -S "$plugin" 2>/dev/null)
if [ -n "$owner" ]; then
    [[ "$owner" == vdr-plugin-suiteosd:* || "$owner" == vdr-plugin-suiteosd:*:* ]] || { die "Unerwarteter Paket-Owner"; exit 1; }
    pkgmode=yes
    oldver=$(dpkg-query -W -f='${Version}' vdr-plugin-suiteosd) || exit 1
    arch=$(dpkg-query -W -f='${Architecture}' vdr-plugin-suiteosd) || exit 1
    # Existing matching archive or a dpkg-repack of the installed package.
    olddeb=""
    for deb in /var/cache/apt/archives/vdr-plugin-suiteosd_*.deb "$OSD_DIR"/../vdr-plugin-suiteosd_*.deb; do
        [ -f "$deb" ] || continue
        [ "$(dpkg-deb -f "$deb" Version)" = "$oldver" ] && [ "$(dpkg-deb -f "$deb" Architecture)" = "$arch" ] || continue
        rm -rf -- "$backup/check" && mkdir -p "$backup/check" || exit 1
        dpkg-deb -x "$deb" "$backup/check" || exit 1
        if cmp -s "$backup/check$plugin" "$plugin"; then
            cp -a -- "$deb" "$backup/previous.deb" || exit 1
            olddeb="$backup/previous.deb"; break
        fi
    done
    if [ -z "$olddeb" ] && command -v dpkg-repack >/dev/null; then
        (cd "$backup" && dpkg-repack vdr-plugin-suiteosd) || exit 1
        for deb in "$backup"/vdr-plugin-suiteosd_*.deb; do
            [ -f "$deb" ] || continue
            rm -rf -- "$backup/check" && mkdir -p "$backup/check" || exit 1
            dpkg-deb -x "$deb" "$backup/check" || exit 1
            if cmp -s "$backup/check$plugin" "$plugin" && [ "$(dpkg-deb -f "$deb" Version)" = "$oldver" ]; then
                cp -a -- "$deb" "$backup/previous.deb" || exit 1; olddeb="$backup/previous.deb"; break
            fi
        done
    fi
    [ -n "$olddeb" ] || { die "Kein verifiziertes Rueckrollpaket; nichts installiert ($backup)"; exit 1; }
    cd "$OSD_DIR" || exit 1
    ver=$(dpkg-parsechangelog -SVersion) || exit 1
    ver="${ver#*:}"
    # All debian/rules override_dh_auto_test targets already ran successfully.
    DEB_BUILD_OPTIONS="${DEB_BUILD_OPTIONS:+$DEB_BUILD_OPTIONS }nocheck" dpkg-buildpackage -b -nc -us -uc || exit 1
    newdeb="$(dirname "$OSD_DIR")/vdr-plugin-suiteosd_${ver}_${arch}.deb"
    [ -f "$newdeb" ] || exit 1
    dpkg-deb -x "$newdeb" "$backup/new-package" || exit 1
    [ -f "$backup/new-package$plugin" ] || exit 1
    # dh_strip can change bytes; package staging must originate from the tested build.
    [ "$(sha256sum "$OSD_DIR/libvdr-suiteosd.so" | cut -d' ' -f1)" = "${tested[4]}" ] || exit 1
    cp -a -- "$newdeb" "$backup/candidate.deb" || exit 1
fi
cd "$CORE_DIR" || exit 1
installer=(python3 tools/install_daemon.py)
# Official check refuses unknown installed provenance or DB review required.
# No schema change in NP.3b itself; other differences from the live Core must
# not be silently approved. Preserve all old DB contents.
check=$("${installer[@]}" check --sha "$sha" 2>&1); rc=$?
printf '%s\n' "$check"
[ "$rc" = 0 ] && grep -Fxq 'DB_BACKUP_DECISION=NOT_REQUIRED' <<< "$check" || { die "Core-Installer verlangt gesonderte DB-/Quellpruefung; keine Installation"; exit 1; }
guard_recordings || exit 1
core_updated=no; osd_touched=no
rollback() {
    local failed=0
    trap - INT TERM
    if [ "$osd_touched" = yes ] && systemctl is-active --quiet vdr && ! guard_recordings; then
        echo "ROLLBACK_OSD=ZURUECKGESTELLT_AUFNAHMESCHUTZ BACKUP=$backup"
        failed=1
    elif [ "$osd_touched" = yes ]; then
        if ! systemctl stop vdr; then
            echo "ROLLBACK_OSD=STOP_FEHLER BACKUP=$backup"
            failed=1
        elif [ "$pkgmode" = yes ]; then
            dpkg -i "$backup/previous.deb" || failed=1
        else
            tmp=$(mktemp "${plugin}.rollback.XXXXXXXX") && cp -a "$backup/previous-suiteosd.so" "$tmp" && mv -fT "$tmp" "$plugin" || failed=1
        fi
        systemctl start vdr || failed=1
        cmp -s "$backup/previous-suiteosd.so" "$plugin" || failed=1
    fi
    if [ "$core_updated" = yes ]; then
        "${installer[@]}" rollback --sha "$sha" --confirm-rollback || failed=1
    fi
    echo "ROLLBACK_EXIT=$failed BACKUP=$backup"
    return "$failed"
}
trap 'rollback; exit 1' INT TERM
"${installer[@]}" apply --sha "$sha" --confirm-apply || { die "Core-Installer fehlgeschlagen (eigener Rollback)"; exit 1; }
core_updated=yes
# Core restart may have taken time. Revalidate immediately before VDR stop.
guard_recordings || { rollback; exit 1; }
osd_touched=yes
systemctl stop vdr || { rollback; exit 1; }
if [ "$pkgmode" = yes ]; then
    dpkg -i "$backup/candidate.deb" || { rollback; exit 1; }
    cmp -s "$backup/new-package$plugin" "$plugin" || { rollback; exit 1; }
else
    tmp=$(mktemp "${plugin}.np3b.XXXXXXXX") || { rollback; exit 1; }
    install -m "$(stat -c %a "$plugin")" -o "$(stat -c %u "$plugin")" -g "$(stat -c %g "$plugin")" "$OSD_DIR/libvdr-suiteosd.so" "$tmp" &&
        mv -fT "$tmp" "$plugin" || { rollback; exit 1; }
fi
systemctl start vdr || { rollback; exit 1; }
for i in $(seq 1 30); do
    pid=$(systemctl show -p MainPID --value vdr)
    if systemctl is-active --quiet vdr && [ "$pid" -gt 0 ] 2>/dev/null && grep -Fq " $plugin" "/proc/$pid/maps" 2>/dev/null; then break; fi
    sleep 1
done
perf=$(timeout 8 svdrpsend PLUG suiteosd PERF STATUS) || { rollback; exit 1; }
systemctl is-active --quiet vdr && systemctl is-active --quiet vdr-suite-daemon &&
    grep -Fq " $plugin" "/proc/$pid/maps" && cmp -s "$candidate" /usr/sbin/vdr-suite-daemon &&
    grep -Eq '^250[- ]HOME_TRACE=(ON|OFF)' <<< "$perf" || { rollback; exit 1; }
trap - INT TERM
echo "ERGEBNIS=NP3B_INSTALLATION_PASS"
echo "BACKUP=$backup"
echo "OSD_INSTALLATIONSART=$pkgmode PLUGIN=$plugin"
echo "CORE_SHA=$sha"
echo "VDR_NEUSTART=JA CORE_NEUSTART=JA"
echo "TV_FUNKTIONSABNAHME=NOT_VERIFIED"
)
