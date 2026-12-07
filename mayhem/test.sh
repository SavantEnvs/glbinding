#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# 1) Upstream's gtest suite (source/tests/glbinding-test), built by build.sh with normal flags.
#    Results come from its --gtest_output XML: a testcase with a <failure> is failed, one gtest marks
#    skipped is skipped, the rest passed. The two GLFW tests (Regression_185.GLbooleanReturnValueCall,
#    Regression_198.releaseContext) SUCCEED() and return when glfwInit() fails; with no X11/Wayland
#    display that is all they do, so they count as skipped, not passed. A missing binary, a missing or
#    unparsable XML report, or fewer than GTEST_MIN testcases counts the whole suite as failed.
GTEST_MIN=16
GTEST_BIN="$SRC/build-test/glbinding-test"
GTEST_XML="${TMPDIR:-/tmp}/glbinding-gtest-$$.xml"
rm -f "$GTEST_XML"
gp=0 gf=$GTEST_MIN gs=0
if [ -x "$GTEST_BIN" ]; then
  "$GTEST_BIN" --gtest_output="xml:$GTEST_XML"; grc=$?
  nodisplay=1; [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && nodisplay=0
  if counts=$(python3 -I - "$GTEST_XML" "$nodisplay" "$GTEST_MIN" <<'PY'
import sys, xml.etree.ElementTree as ET
path, nodisplay, minimum = sys.argv[1], sys.argv[2] == "1", int(sys.argv[3])
gpu = {("Regression_185", "GLbooleanReturnValueCall"), ("Regression_198", "releaseContext")}
p = f = s = 0
for tc in ET.parse(path).getroot().iter("testcase"):
    if tc.find("failure") is not None:
        f += 1
    elif tc.get("result") == "skipped" or tc.find("skipped") is not None \
            or (nodisplay and (tc.get("classname"), tc.get("name")) in gpu):
        s += 1
    else:
        p += 1
if p + f + s < minimum:
    sys.exit(f"only {p + f + s} gtest testcases, expected >= {minimum}")
print(p, f, s)
PY
  ); then
    read -r gp gf gs <<<"$counts"
    [ "$grc" -ne 0 ] && [ "$gf" -eq 0 ] && gf=1   # non-zero exit with no recorded failure still fails
  else
    echo "could not read gtest results from $GTEST_XML" >&2
  fi
else
  echo "missing $GTEST_BIN — run mayhem/build.sh first" >&2
fi
rm -f "$GTEST_XML"
echo "GTEST passed=$gp failed=$gf skipped=$gs"

# 2) Extra: the known-answer selftest build.sh produced (16 checks against the GL registry tables
#    and ContextInfo over a fake driver). Every check must print PASS; a missing or silent binary fails.
EXPECTED=16
BIN="$SRC/build-test/glbinding-selftest"
sp=0
if [ -x "$BIN" ]; then
  out=$("$BIN" 2>&1); rc=$?
  echo "$out"
  sp=$(grep -c '^PASS ' <<<"$out" || true)
  if [ "$rc" -ne 0 ] || ! grep -q "^SELFTEST passed=$EXPECTED failed=0$" <<<"$out"; then
    [ "$sp" -ge "$EXPECTED" ] && sp=$(( EXPECTED - 1 ))
  fi
else
  echo "missing $BIN — run mayhem/build.sh first" >&2
fi
sf=$(( EXPECTED - sp ))

emit_ctrf "googletest+glbinding-selftest" $(( gp + sp )) $(( gf + sf )) "$gs"
