#!/bin/bash
# Run lt_gemm repeatedly while logging the GPU governor's target clock, GPU temperature and power,
# to see whether run-to-run throughput differences follow the GPU clock.
#   ./variance.sh [fp8|bf16|int8] [runs]
OC=/sys/devices/platform/nvtherm-oc-event/hwmon/hwmon4   # Jetson over-current (power brake) event counters
P=${1:-fp8}; N=${2:-6}; D=$(dirname "$0"); OUT=${OUT:-/tmp/variance_$$}; mkdir -p "$OUT"
( while :; do echo "$(date +%s.%N) $(cat /sys/class/devfreq/gpu-gpc-0/target_freq)"; sleep 0.02; done ) > "$OUT/freq.log" &
FP=$!
tegrastats --interval 200 --logfile "$OUT/tegra.log" --start
for i in $(seq 1 "$N"); do
  t0=$(date +%s.%N); o0=$(cat $OC/oc2_event_cnt $OC/oc3_event_cnt | paste -sd+ | bc)
  "$D/lt_gemm" -v "$P" > "$OUT/run$i.txt"
  t1=$(date +%s.%N); o1=$(cat $OC/oc2_event_cnt $OC/oc3_event_cnt | paste -sd+ | bc)
  echo "$t0 $t1 $((o1-o0))" > "$OUT/run$i.span"
done
tegrastats --stop; kill $FP
for i in $(seq 1 "$N"); do
  read t0 t1 oc < "$OUT/run$i.span"
  tf=$(grep -A1 '^TUNED' "$OUT/run$i.txt" | tail -1 | sed -E 's/.*->  ([0-9.]+) (T[A-Z]*\/s).*clock ([0-9]+) MHz.*/\1 \2 @ \3 MHz/')
  df=$(grep -A1 '^DEFAULT' "$OUT/run$i.txt" | tail -1 | sed -E 's/.*->  ([0-9.]+) (T[A-Z]*\/s).*clock ([0-9]+) MHz.*/\1 \2 @ \3 MHz/')
  win=$(grep '^TUNED' "$OUT/run$i.txt" | grep -oE 'tile=[0-9]+')
  gov=$(awk -v a=$t0 -v b=$t1 '$1>=a&&$1<=b{s+=$2;n++; if($2>m)m=$2} END{printf "%.0f avg / %.0f max", s/n/1e6, m/1e6}' "$OUT/freq.log")
  echo "run $i  tuned $tf ($win)  default $df  governor: $gov MHz  over-current events: $oc"
done
grep -oE 'gpu@[0-9.]+C|VDD_GPU [0-9]+mW' "$OUT/tegra.log" | paste - - | awk '{t=$1; sub("gpu@","",t); sub("C","",t); w=$3; sub("mW","",w); if(t>mt)mt=t; if(w>mw)mw=w} END{printf "max GPU temp %.1f C, max VDD_GPU %.1f W\n", mt, mw/1000}'
echo "logs: $OUT"
