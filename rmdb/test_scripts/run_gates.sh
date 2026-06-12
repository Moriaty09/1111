#!/bin/bash
# 三绿门禁：十题功能回归（golden diff）+ 自检型并发/恢复测试 + t10 比值
# 用法: ./run_gates.sh record   首次录制 golden 基线
#       ./run_gates.sh          全量校验（默认）
#       ./run_gates.sh quick    只跑 sql golden 回归（跳过耗时 perf/stress）
set -u
cd "$(dirname "$0")"
MODE=${1:-check}
GOLDEN=golden
mkdir -p "$GOLDEN"

SQL_TESTS="t2_p1 t2_p2 t2_p3 t2_p4 t2_p5 t3_p1 t3_p2 t3_p3 t4_all t5_p1 t5_p2 t5_p3 t6_p1 t6_p2 t7_p1 t7_p2 t8_p1 t_p0_arith"
fail=0

for t in $SQL_TESTS; do
  rm -rf "../build/gate_$t"
  if ! python3 sqltest.py "gate_$t" "$t.sql" >"/tmp/gate_$t.log" 2>&1; then
    echo "FAIL $t (driver error, see /tmp/gate_$t.log)"; fail=1; continue
  fi
  out="../build/gate_$t/output.txt"
  if [ "$MODE" = "record" ]; then
    cp "$out" "$GOLDEN/$t.out" && echo "recorded $t"
  else
    if diff -q "$GOLDEN/$t.out" "$out" >/dev/null 2>&1; then
      echo "PASS $t"
    else
      echo "FAIL $t (output.txt diverged; diff $GOLDEN/$t.out $out)"; fail=1
    fi
  fi
done

if [ "$MODE" != "quick" ]; then
  for py in t3_stress.py t9_test.py t9_test2.py t10_test.py t_lock_stress.py t_crash_concurrent.py tpcc_bench.py; do
    if python3 "$py" >"/tmp/gate_${py%.py}.log" 2>&1; then
      echo "PASS $py"
    else
      echo "FAIL $py (see /tmp/gate_${py%.py}.log)"; fail=1
    fi
  done
  # t7_perf / t10_perf：按输出判定（PERF PASS）
  for py in t7_perf.py t10_perf.py; do
    python3 "$py" >"/tmp/gate_${py%.py}.log" 2>&1
    if grep -q "PERF PASS" "/tmp/gate_${py%.py}.log"; then
      echo "PASS $py ($(grep -Eo 'ratio=[0-9.]+' "/tmp/gate_${py%.py}.log" | head -1))"
    else
      echo "FAIL $py (see /tmp/gate_${py%.py}.log)"; fail=1
    fi
  done
fi

if [ $fail -eq 0 ]; then echo "ALL GATES GREEN"; else echo "GATES RED"; fi
exit $fail
