#!/bin/bash
# Build exact committed sources, optionally install both with verified rollback.
# INSTALL=1 RUN=1 ./tools/yavdr-qa.sh VV_CHECKOUT OSD_CHECKOUT
# BOOKMARKS=1 explicitly permits the optional five-slot bookmark test.
# SUDO_FD_COUNT=1 permits noninteractive sudo only for the read-only FD count.
set +e; set +u; set +o pipefail

die(){ echo "FAIL $*" >&2; exit 1; }

# Only an exact package/version/architecture is eligible; reject ambiguity.
matches_package(){
    [ -f "$1" ] &&
    [ "$(dpkg-deb -f "$1" Package 2>/dev/null)" = "$2" ] &&
    [ "$(dpkg-deb -f "$1" Version 2>/dev/null)" = "$3" ] &&
    [ "$(dpkg-deb -f "$1" Architecture 2>/dev/null)" = "$4" ]
}

find_package(){
    local dir=$1 name=$2 version=$3 arch=$4 f found=
    for f in "$dir"/*.deb; do
        matches_package "$f" "$name" "$version" "$arch" || continue
        [ -z "$found" ] || return 1
        found=$f
    done
    [ -n "$found" ] || return 1
    printf '%s\n' "$found"
}

installed_plugin(){
    local package=$1 plugin=$2 f count=0 chosen= abi listing
    # Sourcing the helper outside its CLI must also work (ABI may be unset).
    abi=${ABI:-$(pkg-config --variable=apiversion vdr)}
    [ -n "$abi" ] || { echo "FAIL PAKET_ABI $package" >&2; return 1; }
    listing=$(dpkg-query -L "$package") || return 1
    while IFS= read -r f; do
        case "$f" in /*/libvdr-"$plugin".so."$abi")
            [ -f "$f" ] || return 1
            chosen=$f; count=$((count+1));;
        esac
    done <<< "$listing"
    [ "$count" = 1 ] || { echo "FAIL PAKET_BIBLIOTHEK $package Anzahl=$count ABI=$abi" >&2; return 1; }
    printf '%s\n' "$chosen"
}

same_library(){
    local deb=$1 lib=$2 extracted
    extracted=$(mktemp -d "$WORK/extract.XXXXXX") || return 1
    dpkg-deb -x "$deb" "$extracted" && cmp -s "$lib" "$extracted$lib"
    local rc=$?
    rm -rf -- "$extracted"
    return "$rc"
}

backup_package(){
    local package=$1 plugin=$2 dir=$3 version arch lib f
    version=$(dpkg-query -W -f='${Version}' "$package") || return 1
    arch=$(dpkg-query -W -f='${Architecture}' "$package") || return 1
    lib=$(installed_plugin "$package" "$plugin") || return 1
    mkdir -p "$dir" || return 1
    # Prefer the exact cached package, but check the actual installed library.
    for f in /var/cache/apt/archives/"$package"_*.deb; do
        if matches_package "$f" "$package" "$version" "$arch" && same_library "$f" "$lib"; then
            cp -- "$f" "$dir/rollback.deb" || return 1
            return 0
        fi
    done
    (cd "$dir" && apt-get download "$package=$version" >&2)
    f=$(find_package "$dir" "$package" "$version" "$arch")
    if [ -n "$f" ] && same_library "$f" "$lib"; then
        mv -- "$f" "$dir/rollback.deb" || return 1
        return 0
    fi
    # Local-only packages often are not downloadable. Repack installed bytes.
    command -v dpkg-repack >/dev/null || return 1
    mkdir "$dir/repack" || return 1
    (cd "$dir/repack" && sudo dpkg-repack "$package" >&2) || return 1
    f=$(find_package "$dir/repack" "$package" "$version" "$arch") || return 1
    same_library "$f" "$lib" && cp -- "$f" "$dir/rollback.deb"
}

verify_installed(){
    local deb=$1 package=$2 plugin=$3 version actual status arch lib
    version=$(dpkg-deb -f "$deb" Version) || return 1
    arch=$(dpkg-deb -f "$deb" Architecture) || return 1
    matches_package "$deb" "$package" "$version" "$arch" || return 1
    actual=$(dpkg-query -W -f='${Version}' "$package") || return 1
    status=$(dpkg-query -W -f='${Status}' "$package") || return 1
    [ "$actual" = "$version" ] || {
        echo "FAIL PAKET_VERSION $package expected=$version actual=$actual" >&2; return 1;
    }
    [ "$status" = "install ok installed" ] || {
        echo "FAIL PAKET_STATUS $package $status" >&2; return 1;
    }
    [ "$(dpkg-query -W -f='${Architecture}' "$package")" = "$arch" ] || {
        echo "FAIL PAKET_ARCHITEKTUR $package" >&2; return 1;
    }
    lib=$(installed_plugin "$package" "$plugin") || return 1
    same_library "$deb" "$lib" || {
        echo "FAIL PAKET_BYTES $package $lib" >&2; return 1;
    }
    echo "PASS PAKETIDENTITAET $package $version $lib"
}

qa_version(){
    local base=$1 sha=$2 installed=$3
    # 'v' sorts after every legacy hexadecimal SHA. Nanoseconds order builds
    # independently of the hash; the installed same-base QA version is a floor.
    python3 - "$base" "$sha" "$installed" <<'PYVERSION'
import re, sys, time
base, sha, installed = sys.argv[1:]
stamp = time.time_ns()
previous = re.fullmatch(re.escape(base) + r"\+qa\.v([0-9]+)\.[0-9a-f]{12}", installed)
if previous:
    stamp = max(stamp, int(previous.group(1)) + 1)
print(f"{base}+qa.v{stamp}.{sha[:12]}")
PYVERSION
}

build(){
    local source=$1 package=$2 dir=$3 sha version arch installed
    sha=$(git -C "$source" rev-parse --verify HEAD) || return 1
    mkdir -p "$dir/source" || return 1
    # Build exactly HEAD; do not rewrite or discard any working-tree file.
    git -C "$source" archive "$sha" > "$dir/source.tar" || return 1
    tar -xf "$dir/source.tar" -C "$dir/source" || return 1
    rm -- "$dir/source.tar"
    if [ -f "$dir/source/debian/changelog" ]; then
        version=$(dpkg-parsechangelog -l "$dir/source/debian/changelog" -S Version) || return 1
    elif [ "$package" = vdr-plugin-vaapivideo ]; then
        # Upstream release workflow generates changelog from PLUGIN_VERSION.
        version=$(sed -n 's/.*PLUGIN_VERSION[^"]*"\([0-9][0-9.]*\)".*/\1/p' "$dir/source/src/common.h")
        [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || return 1
    else
        return 1
    fi
    installed=$(dpkg-query -W -f='${Version}' "$package" 2>/dev/null)
    version=$(qa_version "$version" "$sha" "$installed") || return 1
    {
        printf '%s (%s) resolute; urgency=medium\n\n  * QA-Build %s\n\n -- QA <qa@localhost>  %s\n\n' \
            "$package" "$version" "$sha" "$(date -R)"
        if [ -f "$dir/source/debian/changelog" ]; then cat "$dir/source/debian/changelog"; fi
    } > "$dir/changelog" || return 1
    mv -- "$dir/changelog" "$dir/source/debian/changelog" || return 1
    arch=$(dpkg --print-architecture) || return 1
    if [ "$package" = vdr-plugin-vaapivideo ]; then
        make -C "$dir/source" check-still-master >&2 || return 1
    fi
    (cd "$dir/source" && dpkg-checkbuilddeps && dpkg-buildpackage -b -us -uc -j2) >&2 || return 1
    find_package "$dir" "$package" "$version" "$arch"
}

wait_vdr(){
    local i
    for i in $(seq 1 30); do
        systemctl is-active --quiet vdr && svdrpsend PLUG vaapivideo STAT 2>/dev/null | grep -Eq '^900[ -]Decoder: Ready' && return 0
        sleep 1
    done
    return 1
}

rollback(){
    echo "ROLLBACK_START $WORK" >&2
    if systemctl is-active --quiet vdr && ! python3 "$ACC" --check-recordings; then
        echo "ROLLBACK=MANUAL_REQUIRED (Aufnahmeschutz) $WORK" >&2
        return 1
    fi
    sudo systemctl stop vdr &&
    sudo dpkg -i "$OLD_VV" "$OLD_OSD" &&
    sudo systemctl start vdr && wait_vdr &&
    verify_installed "$OLD_VV" vdr-plugin-vaapivideo vaapivideo &&
    verify_installed "$OLD_OSD" vdr-plugin-suiteosd suiteosd
    local rc=$?
    # Even on a failing package rollback, attempt to restore service availability.
    sudo systemctl start vdr
    if [ "$rc" = 0 ]; then echo "ROLLBACK=PASS"; else echo "ROLLBACK=FAILED $WORK" >&2; fi
    return "$rc"
}

transaction(){
    # Roll back on failed installation, start, or actual library/status readback.
    sudo systemctl stop vdr || return 1
    if sudo dpkg -i "$VVDEB" "$OSDDEB" &&
       verify_installed "$VVDEB" vdr-plugin-vaapivideo vaapivideo &&
       verify_installed "$OSDDEB" vdr-plugin-suiteosd suiteosd &&
       sudo systemctl start vdr && wait_vdr &&
       verify_installed "$VVDEB" vdr-plugin-vaapivideo vaapivideo &&
       verify_installed "$OSDDEB" vdr-plugin-suiteosd suiteosd &&
       python3 "$ACC"; then
        echo "INSTALLATION=PASS"
        return 0
    fi
    rollback
    return 1
}

# Sourceable for package/transaction regression tests, no side effects.
[ "${BASH_SOURCE[0]}" = "$0" ] || return 0

[ "$#" = 2 ] || die "Aufruf: $0 VV_CHECKOUT OSD_CHECKOUT"
[ "$(id -u)" != 0 ] || die "Paketbau als normaler Benutzer (sudo nur fuer Installation)"
VV=$(git -C "$1" rev-parse --show-toplevel) || die "VAAPI-Checkout"
OSD=$(git -C "$2" rev-parse --show-toplevel) || die "SuiteOSD-Checkout"
# Use exactly the committed QA script and tests from the isolated SuiteOSD build.
for c in dpkg-buildpackage dpkg-checkbuilddeps svdrpsend python3; do command -v "$c" >/dev/null || die "fehlt: $c"; done
if [ "${RUN:-0}" = 1 ]; then command -v ffmpeg >/dev/null || die "fehlt: ffmpeg"; fi
WORK=$(mktemp -d "$HOME/vdr-suite-qa.XXXXXX") || die "Temporaerverzeichnis"
echo "QA_ARTEFAKTE=$WORK"
ABI=$(pkg-config --variable=apiversion vdr) || die "VDR ABI"
[ -n "$ABI" ] || die "VDR ABI unbekannt"

VVDEB=$(build "$VV" vdr-plugin-vaapivideo "$WORK/vaapi") || die "VAAPI-Build"
OSDDEB=$(build "$OSD" vdr-plugin-suiteosd "$WORK/osd") || die "SuiteOSD-Build"
ACC=$WORK/osd/source/tools/yavdr_acceptance.py
echo "PASS Pakete: $VVDEB $OSDDEB"
sha256sum "$VVDEB" "$OSDDEB"

if [ "${INSTALL:-0}" = 1 ]; then
    python3 "$ACC" --check-recordings || die "Aufnahmeschutz"
    backup_package vdr-plugin-vaapivideo vaapivideo "$WORK/old-vaapi" || die "kein verifiziertes VAAPI-Rollback-Paket (ggf. dpkg-repack installieren)"
    backup_package vdr-plugin-suiteosd suiteosd "$WORK/old-osd" || die "kein verifiziertes SuiteOSD-Rollback-Paket"
    OLD_VV=$WORK/old-vaapi/rollback.deb
    OLD_OSD=$WORK/old-osd/rollback.deb
    sha256sum "$OLD_VV" "$OLD_OSD"
    python3 "$ACC" --check-recordings || die "Aufnahmeschutz"
    # The operator must keep VDR/remote idle during the explicitly authorized run.
    trap 'trap - INT TERM; rollback; exit 130' INT TERM
    transaction || die "Installation fehlgeschlagen; Rollback siehe Ausgabe"
    trap - INT TERM
else
    echo "SKIP Installation (INSTALL=1 nicht gesetzt)"
fi

if [ "${RUN:-0}" = 1 ]; then
    args=(--run)
    [ "${BOOKMARKS:-0}" = 1 ] && args+=(--allow-bookmarks)
    [ "${SUDO_FD_COUNT:-0}" = 1 ] && args+=(--sudo-fd-count)
    python3 "$ACC" "${args[@]}"
else
    python3 "$ACC"
fi
