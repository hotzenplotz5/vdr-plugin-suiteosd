#!/usr/bin/env bash
set +e
set +u
set +o pipefail
(
source "$(dirname -- "${BASH_SOURCE[0]}")/np3b-common.sh" || exit 1
export LC_ALL=C
systemctl is-active vdr vdr-suite-daemon vdr-suite-backend-agent || exit 1
pid=$(systemctl show -p MainPID --value vdr)
[ "$pid" -gt 0 ] 2>/dev/null || exit 1
api=$(pkg-config --variable=apiversion vdr) || exit 1
plugin="/usr/lib/vdr/plugins/libvdr-suiteosd.so.$api"
grep -Fq " $plugin" "/proc/$pid/maps" || exit 1
sha256sum /usr/sbin/vdr-suite-daemon "$plugin" || exit 1
grep -E '^(VmRSS|VmHWM):' "/proc/$pid/status"
status=$(timeout 8 svdrpsend PLUG suiteosd PERF STATUS) || exit 1
if grep -q '^250 HOME_TRACE=ON' <<< "$status"; then previous=ON
elif grep -q '^250 HOME_TRACE=OFF' <<< "$status"; then previous=OFF
else die "PERF-Status unklar"; exit 1; fi
restore() { timeout 8 svdrpsend PLUG suiteosd PERF "$previous" >/dev/null; }
trap 'restore' EXIT
trap 'exit 130' INT TERM
reply=$(timeout 8 svdrpsend PLUG suiteosd PERF ON) || exit 1
grep -q '^250 HOME_TRACE=ON' <<< "$reply" || exit 1
start=$(date --iso-8601=seconds)
# Existing interactive TV owner: never send delete/play commands.
# Automatic sample collection; navigate manually in the advised interval.
echo "MESSUNG_START=$start"
echo "Jetzt am TV: Home neu oeffnen, New, Movies, Genres (Mitglieder), Ordner, Serien/Staffel oeffnen, zurueck und warm wiederholen; zum Schluss Home schliessen."
echo "Keine Loeschaktion. Aufnahmen und Wiedergabe werden vom VDR weiterhin verwaltet."
seconds="${NP3B_DIAG_SECONDS:-90}"
[[ "$seconds" =~ ^[0-9]+$ ]] && ((seconds>=15 && seconds<=600)) || exit 1
sleep "$seconds"
restore
trap - EXIT
log=$(mktemp /tmp/np3b-perf.XXXXXXXX) || exit 1
chmod 600 "$log"
journalctl -u vdr --since "$start" --no-pager -o cat > "$log" || exit 1
python3 - "$log" <<'PY'
import re,sys,collections,statistics
lines=open(sys.argv[1],errors='replace').read().splitlines()
route=collections.Counter(); stages=collections.Counter(); durations=collections.defaultdict(list)
perworker=collections.defaultdict(collections.Counter)
frames=collections.defaultdict(list)
for s in lines:
    kv=dict(re.findall(r'(\w+)=([^\s]+)',s))
    if 'HOME_HTTP ' in s:
        r=kv.get('route','unknown'); route[(r,kv.get('http','?'))]+=1
        perworker[(kv.get('run','?'),kv.get('id','?'))][r]+=1
        try: durations[r].append(int(kv['duration_us']))
        except (KeyError,ValueError): pass
    if 'HOME_TRACE ' in s and kv.get('stage') in ('compact_native_match','compact_native_detail_fallback','genre_members_published','series_rail_ready','folder_rail_ready'):
        stages[kv['stage']]+=1
        perworker[(kv.get('run','?'),kv.get('id','?'))][kv['stage']]+=1
    if 'HOME_RAIL_FRAME ' in s:
        try: frames[kv['section']].append((int(kv['cards']),int(kv['artwork'])))
        except (KeyError,ValueError): pass
for (r,status),n in sorted(route.items()): print(f'HTTP_ROUTE={r} HTTP={status} COUNT={n}')
for r,values in sorted(durations.items()):
    values.sort(); p95=values[(95*len(values)+99)//100-1]
    print(f'ROUTE={r} N={len(values)} MEDIAN_US={statistics.median(values):.0f} P95_US={p95} MAX_US={values[-1]}')
for stage,n in sorted(stages.items()):print(f'STAGE={stage} COUNT={n}')
for section,values in sorted(frames.items()):
    print(f'FRAME_SECTION={section} FRAMES={len(values)} MAX_CARDS={max(x[0] for x in values)} MAX_ARTWORK={max(x[1] for x in values)}')
# Correlate actual detail requests with compact-match workers; rich detail
# opens and series repair are not identity-N+1 and may have separate workers.
proven=[v for v in perworker.values() if v['compact_native_match'] and not v['compact_native_detail_fallback']]
unexpected=sum(v['recording_detail'] for v in proven)
print(f'COMPACT_ONLY_WORKERS={len(proven)} DETAIL_GETS_IN_COMPACT_ONLY_WORKERS={unexpected}')
print('COMPACT_N_PLUS_1_SAMPLE='+('NOT_VERIFIED' if not proven else 'PASS' if unexpected==0 else 'CHECK_REQUIRED'))
print('TV_REAL_CONTENT_AND_PLAYBACK=NOT_VERIFIED_BY_LOG_ONLY')
for line in lines:
    if re.search(r'HOME_PERF(?: |_(?:PROCESS|ARTWORK|OPEN) )',line):print(line)
PY
rc=$?
grep -E '^(VmRSS|VmHWM):' "/proc/$pid/status" 2>/dev/null
# Retain raw trace on host; the summary above has no credentials, paths or filenames.
echo "RAW_LOG_LOCAL=$log"
echo "MESSUNG_ENDE=$(date --iso-8601=seconds)"
exit "$rc"
)
