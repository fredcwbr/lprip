#!/usr/bin/env bash
# Convert a sealed v1/native-plain report, never the live printer source.
# Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu,
# GPT-6.1 Sol, remote headless Linux. No guest, spooler or driver control.
set -euo pipefail
umask 077
usage() {
    printf '%s\n' 'Usage: cvtpdf [--view] [--native-plain] REPORT.lst|REPORT.lst.wire' \
      '       cvtpdf [--view] /absolute/path/to/REPORT.lst' \
      'Basenames resolve under REPORTS_ROOT/BASEDIR/DT.' \
      'Defaults: LPRIP_ROOT/reports; BASEDIR=LP01/clone-test; DT=current UTC YYYYMMDD.' \
      'LPRIP_ROOT defaults to /home/fred/co-scientist-outputs/tmspool/spoolripper.' \
      'TOOLS defaults to /home/fred/co-scientist-outputs/spoolripper/bin.' \
      'FI (or legacy F) may supply the filename; EVC=1 also requests evince.' \
      'Requires the sealed .wire and .READY companions; refuses existing outputs.'
}
fail() { printf 'cvtpdf: %s\n' "$*" >&2; exit 1; }
file='';view=0;force_plain=0
case ${EVC:-0} in 0|false|no|'') ;; 1|true|yes) view=1 ;; *) fail 'EVC must be 0/1, false/true or no/yes';; esac
while (( $# )); do
    case $1 in
        --help|-h) usage;exit 0 ;;
        --view) view=1 ;;
        --native-plain) force_plain=1 ;;
        --) shift;(( $# == 1 )) || { usage >&2;exit 2; };file=$1;shift;break ;;
        -*) usage >&2;exit 2 ;;
        *) [[ -z $file ]] || { usage >&2;exit 2; };file=$1 ;;
    esac
    shift
done
file=${file:-${FI:-${F:-}}}
[[ -n $file ]] || { usage >&2;exit 2; }
file=${file%.wire}
case $file in
    */*) report=$file ;;
    *)
        date_dir=${DT:-$(date -u +%Y%m%d)}
        [[ $date_dir =~ ^[0-9]{8}$ ]] || fail 'DT must be YYYYMMDD'
        runtime=${LPRIP_ROOT:-/home/fred/co-scientist-outputs/tmspool/spoolripper}
        reports=${REPORTS_ROOT:-$runtime/reports}
        report="$reports/${BASEDIR:-LP01/clone-test}/$date_dir/$file"
        ;;
esac
case ${report##*/} in *.lst|*.txt|*.rpt|*.tsv|*.csv) ;; *) fail 'Select a published report filename, including its extension';; esac
[[ -f $report.wire && ! -L $report.wire ]] || fail "Missing/nonregular wire companion: $report.wire"
[[ -f $report.READY && ! -L $report.READY ]] || fail "No regular READY marker: $report.READY (do not convert an active native file)"
# Interpret protocol only in this consumer, never in the column-1 sidecar.
protocol=v1
if [[ -e $report.json || -L $report.json ]];then
    [[ -f $report.json && ! -L $report.json ]] || fail 'Manifest must be a regular nonsymlink file'
    protocol=$(python3 - "$report.json" <<'PY'
import json,sys
with open(sys.argv[1]) as f:
    print(json.load(f).get('wire_protocol','v1'))
PY
    )
fi
if (( force_plain ));then protocol=native-plain/1;fi
filter_options=()
case $protocol in
    native-plain/1) filter_options=(--native-plain) ;;
    v1|lp01-framed-eoj/1) ;;
    *) fail "Unsupported wire protocol: $protocol" ;;
esac
text="$report.1403.txt"
pdf="${report%.*}.pdf"
for output in "$text" "$pdf";do
    [[ ! -e $output && ! -L $output ]] || fail "Refusing existing output: $output"
done
tools=${TOOLS:-/home/fred/co-scientist-outputs/spoolripper/bin}
[[ -x $tools/sim990_1403_filter && -x $tools/prt1403 ]] || fail "Missing executable renderer/filter in $tools"
if (( view ));then command -v evince >/dev/null || fail 'evince is unavailable; omit --view or set EVC=0';fi
# Both outputs are prepared privately on the destination filesystem. The shell's
# noclobber does not protect a renderer's -o argument; hard-link publication does.
# This is NOT a two-file atomic transaction: a final PDF-link failure can leave
# a completed .1403.txt, which is retained and never overwritten automatically.
stage=$(mktemp -d -- "$(dirname -- "$report")/.cvtpdf.XXXXXXXX")
cleanup() { rm -f -- "$stage/wire.1403.txt" "$stage/report.pdf";rmdir -- "$stage" 2>/dev/null || :; }
trap cleanup EXIT
prt_args=(-e)
if grep -q -- '--report-trailers' "$tools/prt1403" 2>/dev/null; then
    prt_args+=(--report-trailers)
fi
"$tools/sim990_1403_filter" "${filter_options[@]}" < "$report.wire" > "$stage/wire.1403.txt"
"$tools/prt1403" "${prt_args[@]}" -i "${report##*/}" \
    -o "$stage/report.pdf" "$stage/wire.1403.txt"
[[ -s $stage/report.pdf ]] || fail 'Renderer did not create a nonempty PDF'
ln -T -- "$stage/wire.1403.txt" "$text"
ln -T -- "$stage/report.pdf" "$pdf"
printf 'Created: %s\n' "$text" "$pdf"
if (( view ));then evince "$pdf" || fail "PDF was created, but evince could not display it: $pdf";fi
