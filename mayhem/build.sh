#!/usr/bin/env bash
#
# mayhem/build.sh — builds Librera's native book parsers for Linux (upstream only builds them with
# the Android NDK) and links the fuzz harnesses and the test driver against them.
#
# Each JNI bridge is compiled with the vendored library it wraps, from the source lists of their
# Android.mk files, against mayhem/shim (a small jni.h, android/log.h, android/bitmap.h and the fake
# JNIEnv in fakejni.c), so the harnesses call the very Java_* functions the app calls:
#   archive: Builder/jni/librera_archive.c + libarchive-3.8.10 (zip, rar, rar5)
#   tiff:    Builder/jni/librera_tiff.c    + libtiff-4.7.2 (+ system libjpeg, zlib)
#   mobi:    Builder/jni/libmobi-0.12 (src/*.c + tools/mobitool.c, its main() renamed)
#   pdf, epub, fb2, html, cbz, xps, svg, image: Builder/jni/libmupdf_librera_1_28_6.c (+ ebookdroidjni.c, jni_concurrent.c, androidfonts.c)
#            over MuPDF 1.28.6 with Builder/jni/~mupdf-1.28.6 overlaid, + libwebp-1.3.2
# Two builds of all of it: "fuzz" (ASan+UBSan, SanCov, DWARF 3) for the harnesses, "test" (plain
# -O1, MuPDF's release build) for the functional test driver mayhem/test.sh runs. Objects go to mayhem/build/, binaries to mayhem/bin/ (both gitignored).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export CC CXX
: "${MUPDF_SRC:=/opt/toolchains/deps/mupdf-1.28.6/src}"

cd "$SRC"
J="$SRC/Builder/jni"
M="$SRC/mayhem"
OUT="$M/build"
mkdir -p "$OUT" "$M/bin"

ARCHIVE_SRCS=(acl blake2s_ref blake2sp_ref check_magic crc32 cryptor entry entry_sparse entry_xattr hmac
  options ppmd7 ppmd8 random rb read read_add_passphrase read_set_options read_support_format_rar
  read_support_format_rar5 read_support_format_zip string string_sprintf time util virtual)
TIFF_SRCS=(aux close codec color compress dir dirinfo dirread dirwrite dumpmode error extension fax3
  fax3sm flush getimage hash_set jpeg luv lzw next ojpeg open packbits pixarlog predict print read
  strip swab thunder tile unix version warning write zip)
MOBI_SRCS=(buffer compression debug encryption index memory meta miniz opf parse_rawml read sha1
  structure util write xmlwriter randombytes)

# compile_lib <variant> <name> <cflags> <src>... : objects + lib<name>.a under $OUT/<variant>/
compile_lib() {
  local variant="$1" name="$2" cflags="$3"; shift 3
  local dir="$OUT/$variant/$name"
  rm -rf "$dir"; mkdir -p "$dir"
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'f="$1"; o="$2/$(echo "$f" | sed "s|^$3/||; s|/|_|g").o"; exec $CC $4 -c "$f" -o "$o"' _ {} "$dir" "$J" "$cflags"
  rm -f "$OUT/$variant/lib$name.a"
  ar rcs "$OUT/$variant/lib$name.a" "$dir"/*.o
}

build_variant() {
  local variant="$1" flags="$2"
  local shim="-I$M/shim"
  local srcs=()

  srcs=(); for s in "${ARCHIVE_SRCS[@]}"; do srcs+=("$J/libarchive-3.8.10/libarchive/archive_$s.c"); done
  compile_lib "$variant" archive \
    "$flags $shim -D_GNU_SOURCE -DPLATFORM_CONFIG_H=\"$J/libarchive-3.8.10/config/android.h\" -I$J/libarchive-3.8.10/libarchive -I$J/libarchive-3.8.10/include -Wno-unused-parameter" \
    "${srcs[@]}" "$J/librera_archive.c"

  srcs=(); for s in "${TIFF_SRCS[@]}"; do srcs+=("$J/libtiff-4.7.2/libtiff/tif_$s.c"); done
  compile_lib "$variant" tiff \
    "$flags $shim -I$J/libtiff-4.7.2/config -I$J/libtiff-4.7.2/libtiff -Wno-unused-parameter -Wno-sign-compare" \
    "${srcs[@]}" "$J/librera_tiff.c"

  srcs=(); for s in "${MOBI_SRCS[@]}"; do srcs+=("$J/libmobi-0.12/src/$s.c"); done
  # mobitool.c is the libmobi CLI with the JNI entry appended: its main() is renamed so it does
  # not clash with the fuzzer's
  compile_lib "$variant" mobi \
    "$flags $shim -std=gnu99 -DUSE_XMLWRITER -Dmain=mobitool_main -I$J/libmobi-0.12/src -I$J/libmobi-0.12/tools" \
    "${srcs[@]}" "$J/libmobi-0.12/tools/common.c" "$J/libmobi-0.12/tools/mobitool.c"

  compile_lib "$variant" fakejni "$flags $shim" "$M/shim/fakejni.c"

  # MuPDF 1.28.6 (pinned tarball in /opt/toolchains/deps) copied out of tree under $OUT, with
  # Librera's patched files overlaid exactly as Builder/link_to_mupdf_1.28.6.sh does, built with
  # MuPDF's own Makefile and the flags of Builder/jni/MuPDF-1.28.6.mk
  local mb="$OUT/$variant/mupdf-src"
  [ -f "$mb/Makefile" ] || { mkdir -p "$mb"; cp -a "$MUPDF_SRC/." "$mb/"; }
  local ov="$J/~mupdf-1.28.6" f dst
  overlay() { local d="$1"; shift; for f in "$@"; do cmp -s "$ov/$f" "$mb/$d/$f" || cp "$ov/$f" "$mb/$d/$f"; done; }
  overlay source/html css-apply.c epub-doc.c html-layout.c html-parse.c html-font.c css-parse.c html-imp.h
  overlay source/cbz mucbz.c muimg.c
  overlay source/fitz load-webp.c image.c unzip.c directory.c xml.c list-device.c stext-search.c bidi.c font.c image-imp.h
  overlay source/pdf pdf-xref.c
  overlay include/mupdf/fitz compressed-buffer.h context.h font.h
  overlay thirdparty/openjpeg/src/lib/openjp2 j2k.c pi.c
  # Three UBSan checks fire on every ordinary PDF by design: alignment (MuPDF packs fz_path
  # objects unaligned into display lists, source/fitz/path.c), function (lcms2 calls its
  # interpolators through a generic function-pointer type, cmslut.c) and pointer-overflow (an
  # empty glyph's NULL FreeType buffer + 0, source/fitz/font.c glyph_from_ft_bitmap). Only those
  # three are relaxed, only for MuPDF and its glue; ASan and the rest of UBSan stay on and halting.
  local mflags="$flags" mbuild=debug
  [ "$variant" = fuzz ] || mbuild=release
  case "$flags" in *-fsanitize=*undefined*) mflags="$flags -fno-sanitize=alignment,function,pointer-overflow" ;; esac
  make -C "$mb" -j"$MAYHEM_JOBS" build=$mbuild OUT=build/fuzzbuild HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no \
    extract=no brotli=no tesseract=no barcode=no USE_SYSTEM_LIBS=no verbose=no \
    XCFLAGS="$mflags -I$J/libwebp-1.3.2/src -I$J/libwebp-1.3.2 -DTOFU_CJK_EXT -DAA_BITS=8 -DFZ_ENABLE_BARCODE=0 -DFZ_ENABLE_SVG=1" \
    libs
  cp "$mb/build/fuzzbuild/libmupdf.a" "$mb/build/fuzzbuild/libmupdf-third.a" "$OUT/$variant/"

  # libwebp 1.3.2 (vendored), which Librera's load-webp.c decodes WebP images with
  srcs=( "$J"/libwebp-1.3.2/src/{dec,demux,dsp,utils}/*.c "$J"/libwebp-1.3.2/sharpyuv/*.c )
  compile_lib "$variant" webp "$flags -I$J/libwebp-1.3.2 -I$J/libwebp-1.3.2/src -DHAVE_MALLOC_H" "${srcs[@]}"

  # the JNI glue itself; -I<a Builder/jni subdirectory> resolves its "../ebookdroid.h" includes
  compile_lib "$variant" mupdfglue \
    "$mflags $shim -DHAVE_ANDROID -I$mb/include -I$J -I$J/libwebp-1.3.2 -Wno-incompatible-pointer-types -Wno-int-conversion" \
    "$J/ebookdroidjni.c" "$J/jni_concurrent.c" "$J/androidfonts.c" "$J/libmupdf_librera_1_28_6.c"
}

LIBS_archive="archive -lz"
LIBS_tiff="tiff -ljpeg -lz"
LIBS_mobi="mobi -lz"
LIBS_pdf="mupdfglue $OUT/fuzz/libmupdf.a $OUT/fuzz/libmupdf-third.a $OUT/fuzz/libwebp.a -lpthread"

# 1) the fuzz build: the project with the sanitizers + SanCov, harnesses linked twice
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
build_variant fuzz "$FUZZ_FLAGS"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$OUT/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"
# the MuPDF targets share one driver: the book's file name picks MuPDF's format handler
HARNESS_archive=fuzz_archive HARNESS_tiff=fuzz_tiff HARNESS_mobi=fuzz_mobi
for t in pdf epub fb2 html cbz xps svg image; do
  printf -v "HARNESS_$t" fuzz_mupdf; printf -v "LIBS_$t" '%s' "$LIBS_pdf"; printf -v "DEFS_$t" '%s' "-DBOOK_NAME=\"book.$t\""
done
# fuzz_image: the first input byte picks the image's file extension (fuzz_mupdf.c IMAGE_EXTS)
DEFS_image="-DIMAGE_BOOK"
MUPDF_TARGETS="pdf epub fb2 html cbz xps svg image"
for t in archive tiff mobi $MUPDF_TARGETS; do
  libs="LIBS_$t"; set -- ${!libs}
  lib="$1"; shift
  h="HARNESS_$t"; d="DEFS_$t"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -D_GNU_SOURCE ${!d:-} -I"$M/shim" -c "$M/harnesses/${!h}.c" -o "$OUT/fuzz/fuzz_$t.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/fuzz/fuzz_$t.o" "$OUT/fuzz/lsan_off.o" \
    "$OUT/fuzz/lib$lib.a" "$OUT/fuzz/libfakejni.a" "$@" -lm -o "$M/bin/fuzz_$t"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/fuzz/standalone_main.o" "$OUT/fuzz/fuzz_$t.o" "$OUT/fuzz/lsan_off.o" \
    "$OUT/fuzz/lib$lib.a" "$OUT/fuzz/libfakejni.a" "$@" -lm -o "$M/bin/fuzz_$t-standalone"
done

# 2) the test build: normal flags, the test drivers mayhem/test.sh runs
build_variant test "-O1 -g $COVERAGE_FLAGS"
$CC -O1 -g $COVERAGE_FLAGS -I"$M/shim" "$M/test/jni_selftest.c" \
  "$OUT/test/libarchive.a" "$OUT/test/libtiff.a" "$OUT/test/libmobi.a" "$OUT/test/libfakejni.a" \
  -ljpeg -lz -lm -o "$OUT/jni_selftest"
# a binary of its own: MuPDF bundles a libjpeg whose symbols clash with the system one libtiff uses
$CC -O1 -g $COVERAGE_FLAGS -I"$M/shim" "$M/test/mupdf_selftest.c" \
  "$OUT/test/libmupdfglue.a" "$OUT/test/libmupdf.a" "$OUT/test/libmupdf-third.a" "$OUT/test/libwebp.a" \
  "$OUT/test/libfakejni.a" -lm -lpthread -o "$OUT/mupdf_selftest"
echo "build.sh: done"
