#!/usr/bin/env bash
#
# mayhem/test.sh — functional test of Librera's JNI bridges, run off-device through the test build
# mayhem/build.sh made (mayhem/build/jni_selftest and mupdf_selftest, normal flags).
# Upstream's own tests of this code are Android instrumentation tests (app/src/androidTest, e.g. NativeTiffDeviceTest), which cannot
# run here; this replays the same kind of checks on committed files:
#   - tiff: page count and sizes of book.tif (3 pages, 2700x24 fax + 97x61 pages, as
#     NativeTiffDeviceTest asserts) and the hashes of the decoded pixels, against golden output;
#   - archive: the entries, sizes and content hashes of a known .cbz, against golden output;
#   - mobi: convertToEpub of a known MOBI succeeds and the EPUB holds the book's text;
#   - mupdf: Librera's MuPDF glue (libmupdf_librera_1_28_6.c over MuPDF 1.28.6 + Librera's overlay)
#     on a small PDF, EPUB and CBZ (made by mayhem/test/make_mupdf_data.py), driven in the order of
#     fuzz_mupdf.c: page count, title/author, outline titles then MuPdfOutline_free, and per page the
#     bounds, getAnnotationsInternal's annotations, the links, text116's text and a render, against
#     golden output.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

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

T="$SRC/mayhem/build/jni_selftest"
TM="$SRC/mayhem/build/mupdf_selftest"
D="$SRC/mayhem/test/data"
E="$SRC/mayhem/test/expected"
if [ ! -x "$T" ] || [ ! -x "$TM" ]; then
  echo "test.sh: $T or $TM missing — run mayhem/build.sh first" >&2
  emit_ctrf jni-selftest 0 1
  exit 1
fi
work="$(mktemp -d "${TMPDIR:-/tmp}/librera-test.XXXXXX")"
trap 'rm -rf "$work"' EXIT

passed=0 failed=0
check() { # check <name> <command...>: pass iff the command succeeds
  local name="$1"; shift
  if "$@"; then echo "PASS $name"; passed=$((passed + 1)); else echo "FAIL $name"; failed=$((failed + 1)); fi
}
golden() { # golden <mode> <file> <expected>
  "$T" "$1" "$2" > "$work/out.txt" 2>&1 && diff -u "$3" "$work/out.txt"
}

for f in book rgb-jpeg rgb-tiled-packbits; do
  check "tiff/$f" golden tiff "$D/$f.tif" "$E/tiff-$f.txt"
done
check "archive/comic" golden archive "$D/comic.cbz" "$E/archive-comic.txt"

mupdf_golden() { # mupdf_golden <ext>: MuPDF's warnings on stderr are not part of the result
  (cd "$D" && "$TM" "book.$1") > "$work/mupdf.txt" 2>/dev/null && diff -u "$E/mupdf-$1.txt" "$work/mupdf.txt"
}
for f in pdf epub cbz; do
  check "mupdf/$f" mupdf_golden "$f"
done

mobi_ok() {
  "$T" mobi "$D/tiny.mobi" "$work/tiny" > "$work/mobi.txt" 2>&1 || return 1
  grep -qx 'Full name: Tiny Book' "$work/mobi.txt" || return 1
  grep -qx 'convert ret=0 epub=yes' "$work/mobi.txt" || return 1
  unzip -p "$work/tiny.epub" OEBPS/part00000.html | grep -q 'Hello from a tiny MOBI book.' || return 1
  unzip -p "$work/tiny.epub" OEBPS/content.opf | grep -q 'Test Author'
}
check "mobi/tiny" mobi_ok

emit_ctrf jni-selftest "$passed" "$failed"
