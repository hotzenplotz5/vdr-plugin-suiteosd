# sourced by the three operator scripts
CORE_DIR="${CORE_DIR:-/home/yavdr/vdr-suite}"
OSD_DIR="${OSD_DIR:-/root/suiteosd-mediaplayer-work}"
NP3B_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)" || return 1
export SYSTEMD_PAGER=cat SYSTEMD_COLORS=0
die() { printf 'ERGEBNIS=FEHLER: %s\n' "$*" >&2; return 1; }
repo() {
    local path="$1" branch="$2" top
    top=$(git -C "$path" rev-parse --show-toplevel) || return 1
    [ "$top" = "$(realpath "$path")" ] || return 1
    [ "$(git -C "$path" branch --show-current)" = "$branch" ] || return 1
    printf 'REPO=%s BRANCH=%s HEAD=%s\n' "$top" "$branch" "$(git -C "$path" rev-parse HEAD)" >&2
}
verify_manifest() {
    local repo="$1" manifest="$2" expected path actual
    while IFS=$'\t' read -r expected path; do
        actual=$(git -C "$repo" hash-object -- "$path") || return 1
        [[ "$actual" == "$expected"* ]] || { die "Quellstand abweichend: $path"; return 1; }
    done < "$manifest"
}
patch_state() {
    if git -C "$1" apply --check "$2"; then printf '%s\n' apply
    elif git -C "$1" apply --reverse --check "$2"; then printf '%s\n' already
    else return 1; fi
}
fingerprint() {
    # Git HEAD + tracked worktree/staged content. The new Core header is also
    # covered by the manifest until it is committed for the real installer.
    (cd "$1" && { git rev-parse HEAD || exit 1; git diff --binary HEAD || exit 1; } | sha256sum | cut -d' ' -f1)
}
guard_recordings() {
    local timers next
    timers=$(timeout 8 svdrpsend LSTT) || return 1
    next=$(timeout 8 svdrpsend NEXT REL) || return 1
    python3 - "$timers" "$next" <<'PY'
import re,sys
def payload(text):
    lines=[x.rstrip('\r') for x in text.splitlines()]
    if not any(x.startswith('220 ') for x in lines) or not any(x.startswith('221 ') for x in lines):
        raise SystemExit('AUFNAHMESCHUTZ=UNBEKANNT (SVDRP)')
    return [x for x in lines if re.match(r'^\d{3}[- ]',x) and not x.startswith(('220 ','221 '))]
timers=payload(sys.argv[1])
if timers!=['550 No timers defined']:
    if not timers or not timers[-1].startswith('250 '):
        raise SystemExit('AUFNAHMESCHUTZ=UNBEKANNT (LSTT)')
    for line in timers:
        m=re.match(r'^250[- ]\d+ (\d+):',line)
        if not m: raise SystemExit('AUFNAHMESCHUTZ=UNBEKANNT (Timerformat)')
        if int(m[1])&8: raise SystemExit('AUFNAHMESCHUTZ=AKTIVE_AUFNAHME')
n=payload(sys.argv[2])
if n!=['550 No active timers']:
    m=re.fullmatch(r'250 \d+ (-?\d+)',n[0]) if len(n)==1 else None
    if not m: raise SystemExit('AUFNAHMESCHUTZ=UNBEKANNT (NEXT)')
    if int(m[1])<300: raise SystemExit('AUFNAHMESCHUTZ=NAECHSTER_TIMER_UNTER_300S')
print('AUFNAHMESCHUTZ=OK')
PY
}
