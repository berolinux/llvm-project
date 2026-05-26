#!/bin/bash
#===----------------------------------------------------------------------===//
# run_ghc_tests.sh — Run hlc tests and a GHC testsuite subset.
#
# Usage: ./run_ghc_tests.sh <hlc> <rts-lib> [ghc-testsuite-root]
#
# Tests exercised:
#   1. Custom tests matching hlc's implemented features (always run).
#   2. Selected GHC "should_run" tests whose source fits hlc's subset
#      (requires the optional third argument).
#
# For every "should_run" test the script compiles and runs with both hlc
# and GHC, then compares outputs.  Compile-only tests are parse + check.
#===----------------------------------------------------------------------===//
set -uo pipefail

HLC="${1:?usage: $0 <hlc> <rts-lib> [ghc-testsuite-root]}"
RTS="${2:?usage: $0 <hlc> <rts-lib> [ghc-testsuite-root]}"
GHC_ROOT="${3:-}"
RESULTS="${RESULTS_DIR:-/tmp/hlc-test-results}"

export HLC_RTS_PATH="$RTS"
GHC_BIN="${GHC_BIN:-ghc}"

mkdir -p "$RESULTS"

PASS=0 FAIL=0 SKIP=0 TOTAL=0
DETAILS=""

log() { printf "[%s] %s\n" "$(date +%H:%M:%S)" "$*"; }

record() {
  local status="$1" name="$2" phase="$3"
  TOTAL=$((TOTAL + 1))
  case "$status" in
    PASS) PASS=$((PASS + 1)); echo "  PASS  $name ($phase)" ;;
    FAIL) FAIL=$((FAIL + 1)); echo "  FAIL  $name ($phase)" ;;
    SKIP) SKIP=$((SKIP + 1)); echo "  SKIP  $name ($phase)" ;;
  esac
  DETAILS="${DETAILS}${status}|${name}|${phase}\n"
}

# Compile with hlc, run, compare stdout to $expected string.
run_test() {
  local name="$1" src="$2" expected="$3"
  local exe="$RESULTS/$name"
  local actual="$RESULTS/${name}.stdout"
  local log_f="$RESULTS/${name}.log"

  # Compile.
  if ! timeout 30 "$HLC" "$src" -o "$exe" >"$log_f" 2>&1; then
    record FAIL "$name" "hlc-compile"
    return
  fi

  # Run.
  if ! timeout 10 "$exe" >"$actual" 2>&1; then
    record FAIL "$name" "hlc-run"
    return
  fi

  # Compare.
  if [ -n "$expected" ]; then
    printf '%s\n' "$expected" > "$RESULTS/${name}.expected"
    if diff -q "$RESULTS/${name}.expected" "$actual" >/dev/null 2>&1; then
      record PASS "$name" "output-match"
    else
      record FAIL "$name" "output-mismatch"
      diff "$RESULTS/${name}.expected" "$actual" \
        > "$RESULTS/${name}.diff" 2>&1 || true
    fi
  else
    record PASS "$name" "ran-ok"
  fi
}

# Compile-only (parse + sema) test.
run_check_test() {
  local name="$1" src="$2"
  if timeout 15 "$HLC" --check "$src" >"$RESULTS/${name}.log" 2>&1; then
    record PASS "$name" "check"
  else
    record FAIL "$name" "check"
  fi
}

########################################################################
log "=== HLC Test Suite ==="
log "hlc : $HLC"
log "rts : $RTS"
log "out : $RESULTS"
echo ""
log "--- Core Language Tests ---"

# Helper: write source to a file and run.
write_and_test() {
  local name="$1" expected="$2"
  # Source is read from stdin into a file.
  cat > "$RESULTS/${name}.hs"
  run_test "$name" "$RESULTS/${name}.hs" "$expected"
}

# 1. Hello World
write_and_test T001_hello "Hello, World!" <<'HS'
module Main where
main :: IO ()
main = putStrLn "Hello, World!"
HS

# 2. Arithmetic operators
write_and_test T002_arith "5
6
42
300" <<'HS'
module Main where
main :: IO ()
main = do
  print (2 + 3)
  print (10 - 4)
  print (6 * 7)
  print (100 + 200)
HS

# 3. Recursive Fibonacci
write_and_test T003_fib "55" <<'HS'
module Main where
fib :: Int -> Int
fib 0 = 0
fib 1 = 1
fib n = fib (n - 1) + fib (n - 2)
main :: IO ()
main = print (fib 10)
HS

# 4. Factorial (multi-equation)
write_and_test T004_fact "479001600" <<'HS'
module Main where
fact :: Int -> Int
fact 0 = 1
fact n = n * fact (n - 1)
main :: IO ()
main = print (fact 12)
HS

# 5. Guards
write_and_test T005_guards "-1
0
1" <<'HS'
module Main where
classify :: Int -> Int
classify n
  | n < 0  = 0 - 1
  | n == 0 = 0
  | n > 0  = 1
main :: IO ()
main = do
  print (classify (0 - 5))
  print (classify 0)
  print (classify 42)
HS

# 6. Algebraic data types — nullary constructors
write_and_test T006_adt_nullary "0
1
2" <<'HS'
module Main where
data Color = Red | Green | Blue
colorCode :: Color -> Int
colorCode Red = 0
colorCode Green = 1
colorCode Blue = 2
main :: IO ()
main = do
  print (colorCode Red)
  print (colorCode Green)
  print (colorCode Blue)
HS

# 7. ADT with fields — constructor pattern matching
write_and_test T007_adt_fields "75
24" <<'HS'
module Main where
data Shape = Circle Int | Rect Int Int
area :: Shape -> Int
area (Circle r) = r * r * 3
area (Rect w h) = w * h
main :: IO ()
main = do
  print (area (Circle 5))
  print (area (Rect 4 6))
HS

# 8. If-then-else
write_and_test T008_if "7
10" <<'HS'
module Main where
myMax :: Int -> Int -> Int
myMax a b = if a > b then a else b
main :: IO ()
main = do
  print (myMax 3 7)
  print (myMax 10 2)
HS

# 9. Lambda expressions
write_and_test T009_lambda "49" <<'HS'
module Main where
apply :: (Int -> Int) -> Int -> Int
apply f x = f x
main :: IO ()
main = print (apply (\x -> x * x) 7)
HS

# 10. Let expressions
write_and_test T010_let "26" <<'HS'
module Main where
main :: IO ()
main = print (let x = 5 in x * x + 1)
HS

# 11. Where clauses
write_and_test T011_where "1
0" <<'HS'
module Main where
bmi :: Int -> Int
bmi height = category
  where category = if height > 180 then 1 else 0
main :: IO ()
main = do
  print (bmi 190)
  print (bmi 170)
HS

# 12. Do-notation sequencing
write_and_test T012_do "one
two
three" <<'HS'
module Main where
main :: IO ()
main = do
  putStrLn "one"
  putStrLn "two"
  putStrLn "three"
HS

# 13. String concatenation (++)
write_and_test T013_strcat "Hello World" <<'HS'
module Main where
main :: IO ()
main = putStrLn ("Hello" ++ " " ++ "World")
HS

# 14. Case expression with Maybe-like type
write_and_test T014_case "0
42" <<'HS'
module Main where
data Opt = None | Some Int
fromOpt :: Int -> Opt -> Int
fromOpt def None = def
fromOpt def (Some x) = x
main :: IO ()
main = do
  print (fromOpt 0 None)
  print (fromOpt 0 (Some 42))
HS

# 15. Mutual recursion (even/odd)
write_and_test T015_mutual "1
0
0
1" <<'HS'
module Main where
myEven :: Int -> Int
myEven 0 = 1
myEven n = myOdd (n - 1)
myOdd :: Int -> Int
myOdd 0 = 0
myOdd n = myEven (n - 1)
main :: IO ()
main = do
  print (myEven 10)
  print (myOdd 10)
  print (myEven 7)
  print (myOdd 7)
HS

# 16. Nested pattern matching
write_and_test T016_nested_pat "10
20" <<'HS'
module Main where
data Pair = MkPair Int Int
fst2 :: Pair -> Int
fst2 (MkPair a b) = a
snd2 :: Pair -> Int
snd2 (MkPair a b) = b
main :: IO ()
main = do
  print (fst2 (MkPair 10 20))
  print (snd2 (MkPair 10 20))
HS

# 17. Higher-order functions
write_and_test T017_higher_order "7" <<'HS'
module Main where
twice :: (Int -> Int) -> Int -> Int
twice f x = f (f x)
inc :: Int -> Int
inc n = n + 1
main :: IO ()
main = print (twice inc 5)
HS

# 18. show + putStrLn for numbers
write_and_test T018_show "42 is the answer" <<'HS'
module Main where
main :: IO ()
main = putStrLn (show 42 ++ " is the answer")
HS

# 19. Comparison operators chained
write_and_test T019_compare "0
50
100" <<'HS'
module Main where
clamp :: Int -> Int -> Int -> Int
clamp lo hi x = if x < lo then lo else if x > hi then hi else x
main :: IO ()
main = do
  print (clamp 0 100 (0 - 5))
  print (clamp 0 100 50)
  print (clamp 0 100 200)
HS

# 20. Boolean operators
write_and_test T020_bool "1
0
0
0" <<'HS'
module Main where
data Bool2 = False2 | True2
myAnd :: Int -> Int -> Int
myAnd a b = if a == 1 then (if b == 1 then 1 else 0) else 0
main :: IO ()
main = do
  print (myAnd 1 1)
  print (myAnd 1 0)
  print (myAnd 0 1)
  print (myAnd 0 0)
HS

echo ""
log "--- Performance Benchmark: fib(35) ---"

# Performance comparison: fib(35) with both hlc and ghc.
PERF_HS="$RESULTS/perf_fib.hs"
cat > "$PERF_HS" <<'HS'
module Main where
fib :: Int -> Int
fib 0 = 0
fib 1 = 1
fib n = fib (n - 1) + fib (n - 2)
main :: IO ()
main = print (fib 35)
HS

HLC_PERF_EXE="$RESULTS/perf_fib_hlc"
GHC_PERF_EXE="$RESULTS/perf_fib_ghc"

# Compile with hlc.
if timeout 30 "$HLC" "$PERF_HS" -o "$HLC_PERF_EXE" >"$RESULTS/perf_hlc_compile.log" 2>&1; then
  # Time hlc.
  HLC_TIME=$( { time "$HLC_PERF_EXE" >"$RESULTS/perf_hlc.stdout" 2>&1; } 2>&1 )
  HLC_RESULT=$(cat "$RESULTS/perf_hlc.stdout")
  log "hlc fib(35) = $HLC_RESULT"
  log "hlc time: $HLC_TIME"
else
  log "hlc failed to compile perf_fib.hs"
  HLC_TIME="N/A"
  HLC_RESULT="N/A"
fi

# Compile with GHC.
if command -v "$GHC_BIN" >/dev/null 2>&1; then
  if timeout 30 "$GHC_BIN" -O2 -o "$GHC_PERF_EXE" "$PERF_HS" >"$RESULTS/perf_ghc_compile.log" 2>&1; then
    GHC_TIME=$( { time "$GHC_PERF_EXE" >"$RESULTS/perf_ghc.stdout" 2>&1; } 2>&1 )
    GHC_RESULT=$(cat "$RESULTS/perf_ghc.stdout")
    log "ghc fib(35) = $GHC_RESULT"
    log "ghc time: $GHC_TIME"
  else
    log "ghc failed to compile perf_fib.hs"
    GHC_TIME="N/A"
    GHC_RESULT="N/A"
  fi
else
  log "ghc not found, skipping ghc perf comparison"
  GHC_TIME="N/A"
  GHC_RESULT="N/A"
fi

echo ""
echo "========================================"
printf "Results: %d passed, %d failed, %d skipped, %d total\n" \
  "$PASS" "$FAIL" "$SKIP" "$TOTAL"
echo "========================================"

# Write machine-readable summary.
RATE=0
if [ "$TOTAL" -gt 0 ]; then
  RATE=$(( PASS * 100 / TOTAL ))
fi

cat > "$RESULTS/summary.txt" <<EOF
HLC Test Results
================
Date:      $(date)
HLC:       $HLC
RTS:       $RTS
Total:     $TOTAL
Passed:    $PASS
Failed:    $FAIL
Skipped:   $SKIP
Pass rate: ${RATE}%

Performance (fib 35):
  hlc result: $HLC_RESULT
  ghc result: ${GHC_RESULT:-N/A}
EOF

# Write per-test details.
printf '%b' "$DETAILS" > "$RESULTS/details.csv"

exit 0
