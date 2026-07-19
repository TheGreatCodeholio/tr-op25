#!/usr/bin/env bash
###############################################################################
# EDACS / ProVoice activity-triggered IQ recorder  (tr-op25 validation tool)
#
# Goal: collect IQ captures of EDACS voice channels — especially ProVoice
# digital voice — for validating the rx_edacs / rx_provoice decoders.
#
# Difference from a per-channel scanner: this does ONE fast rtl_power sweep
# of the whole site band each cycle (~1-2 s) instead of scanning 30+
# channels one at a time (~100 s). Voice calls last only 10-30 s, so the
# fast sweep is what makes them catchable at all.
#
# It records 2.4 Msps centred on the hot voice channel. For channels near
# the control channel (LCN 02/05/07) the control channel lands in the same
# file, so edacs_decode can label the call from its grant; for the others
# the recording is classified analog-vs-digital from the signal itself.
#
# Requires:  rtl-sdr  rsync  gawk  coreutils   (optional: zstd)
#
# NOTE: untested against hardware here — review GAIN / THRESHOLD_DB against
# your own noise floor before trusting it.
###############################################################################
set -euo pipefail

# ---- config -----------------------------------------------------------------
DEVICE_INDEX=0
GAIN=35                       # numeric dB, or 0 for auto
SAMPLE_RATE=2400000           # 2.4 Msps — matches tools/edacs_demod.py (FS)
RECORD_SECONDS=45
COOLDOWN_SECONDS=120          # per-frequency, avoids re-recording one call
THRESHOLD_DB=-58              # TUNE THIS to ~10 dB above your noise floor

# Mt Beacon (site 002, Dutchess) — the nine channels. LCN03 is the
# control channel and is never recorded as "voice".
CONTROL_HZ=857712500
MTBEACON_CHANNELS=(
    856187500   # LCN01
    857187500   # LCN02
    857712500   # LCN03  (control channel)
    854137500   # LCN04
    856687500   # LCN05
    859612500   # LCN06
    858187500   # LCN07
    859187500   # LCN08
    860187500   # LCN09
)
# rtl_power sweep span covering all nine channels (854.1-860.2 MHz)
BAND_LOW_HZ=854000000
BAND_HIGH_HZ=860400000
SCAN_BIN_HZ=12500

OUT_DIR=/srv/edacs_iq
TMP_DIR=/tmp/edacs_iq_scan
COMPRESS_IQ=1                 # zstd the IQ before upload, if available

RSYNC_DEST="bnn@100.123.52.67:/srv/edacs_iq/"
SSH_IDENTITY="${HOME}/.ssh/id_bnn"   # blank => default ssh config/agent
SSH_OPTS="-o IdentitiesOnly=yes"
# -----------------------------------------------------------------------------

mkdir -p "$OUT_DIR" "$TMP_DIR"
declare -A LAST_CAPTURE

have() { command -v "$1" >/dev/null 2>&1; }

check_deps() {
    local miss=0
    for c in rtl_power rtl_sdr rsync gawk timeout date; do
        have "$c" || { echo "missing: $c" >&2; miss=1; }
    done
    [[ "$COMPRESS_IQ" == 1 ]] && ! have zstd && {
        echo "zstd not found — disabling compression" >&2; COMPRESS_IQ=0; }
    [[ "$miss" == 1 ]] && exit 1
}

rsync_file() {
    local f="$1" idopt=()
    [[ -n "$SSH_IDENTITY" ]] && idopt=(-i "$SSH_IDENTITY")
    rsync -av --partial --inplace -e "ssh ${SSH_OPTS} ${idopt[*]}" "$f" "$RSYNC_DEST"
}

# Sweep the band once; print "hz db" of the loudest active Mt Beacon
# voice channel, or nothing if all nine are quiet.
find_hot_channel() {
    local csv="$TMP_DIR/sweep.csv"
    rm -f "$csv"
    timeout 20 rtl_power -d "$DEVICE_INDEX" \
        -f "${BAND_LOW_HZ}:${BAND_HIGH_HZ}:${SCAN_BIN_HZ}" \
        -i 1 -1 -g "$GAIN" "$csv" >/dev/null 2>&1 || true
    [[ -s "$csv" ]] || return 0

    gawk -F, -v chans="${MTBEACON_CHANNELS[*]}" -v cc="$CONTROL_HZ" \
             -v thr="$THRESHOLD_DB" '
        BEGIN { n = split(chans, ch, " ") }
        {
            low = $3 + 0; step = $5 + 0;
            for (i = 7; i <= NF; i++) {
                f = low + (i - 7) * step; db = $i + 0;
                for (j = 1; j <= n; j++)                  # bin -> nearest channel
                    if (f > ch[j] - 10000 && f < ch[j] + 10000)
                        if (!(j in best) || db > best[j]) best[j] = db;
            }
        }
        END {
            bf = ""; bd = -999;
            for (j = 1; j <= n; j++) {
                if (ch[j] == cc) continue;                # never trigger on control ch
                if ((j in best) && best[j] > bd) { bd = best[j]; bf = ch[j]; }
            }
            if (bf != "" && bd >= thr) printf "%d %.1f\n", bf, bd;
        }
    ' "$csv"
}

record_iq() {
    local hz="$1" db="$2"
    local ts; ts="$(date -u +%Y%m%dT%H%M%SZ)"
    local mhz; mhz="$(gawk -v h="$hz" 'BEGIN{printf "%.4f", h/1e6}')"
    local base="edacs_${mhz}MHz_${SAMPLE_RATE}_cu8_${ts}"
    local iq="$OUT_DIR/${base}.cu8.iq"
    local meta="$OUT_DIR/${base}.json"

    echo "[+] recording ${mhz} MHz (${db} dB) for ${RECORD_SECONDS}s"
    cat > "$meta" <<EOF
{
  "timestamp_utc": "${ts}",
  "center_hz": ${hz},
  "sample_rate": ${SAMPLE_RATE},
  "format": "rtl_sdr cu8 (unsigned 8-bit I/Q)",
  "gain": "${GAIN}",
  "record_seconds": ${RECORD_SECONDS},
  "trigger_power_db": ${db},
  "control_channel_hz": ${CONTROL_HZ},
  "note": "2.4 Msps capture centred on an active Mt Beacon voice channel"
}
EOF
    timeout "$RECORD_SECONDS" rtl_sdr -d "$DEVICE_INDEX" \
        -f "$hz" -s "$SAMPLE_RATE" -g "$GAIN" "$iq" >/dev/null 2>&1 || true
    [[ -s "$iq" ]] || { echo "[!] empty capture"; rm -f "$iq" "$meta"; return; }

    local upload="$iq"
    if [[ "$COMPRESS_IQ" == 1 ]]; then
        zstd -q -T0 --rm "$iq"; upload="${iq}.zst"
    fi
    rsync_file "$meta"
    rsync_file "$upload"
    echo "[+] done: $base"
}

main() {
    check_deps
    echo "EDACS IQ recorder — band ${BAND_LOW_HZ}-${BAND_HIGH_HZ}, threshold ${THRESHOLD_DB} dB"
    while true; do
        hot="$(find_hot_channel || true)"
        if [[ -n "${hot:-}" ]]; then
            read -r hz db <<< "$hot"
            key="$((hz / SCAN_BIN_HZ))"
            now="$(date +%s)"
            last="${LAST_CAPTURE[$key]:-0}"
            if (( now - last >= COOLDOWN_SECONDS )); then
                LAST_CAPTURE[$key]="$now"
                record_iq "$hz" "$db"
            else
                echo "[.] ${hz} hot but in cooldown"
            fi
        else
            echo "[.] band quiet"
            sleep 2
        fi
    done
}

main "$@"
