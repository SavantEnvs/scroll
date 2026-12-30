#!/usr/bin/env bash
#
# mayhem/build.sh — builds the scroll client-side code that reads untrusted data (common string
# tokenizers, swaybar status reader, scrollmsg IPC-reply printer, scrollnag config reader) with the fuzz
# sanitizers, one libFuzzer + one -standalone binary per harness, and the NORMAL-flag selftest for test.sh.
# The compositor itself (sway/, wlroots) is not built: wlroots 0.21 needs wayland >= 1.24 and
# wayland-protocols >= 1.48, which debian trixie does not carry.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}"
: "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
B="$SRC/build/mayhem"          # build/ is gitignored upstream
G="$B/gen"
mkdir -p "$G" "$B/include" "$B/obj-fuzz" "$B/obj-norm"

# --- generated inputs: config.h and the wayland protocol glue (what meson does) ---------------------
cat > "$B/include/config.h" <<'CONF'
#define HAVE_GDK_PIXBUF 0
#define HAVE_LIBSYSTEMD 0
#define HAVE_LIBELOGIND 0
#define HAVE_BASU 0
#define HAVE_TRAY 0
#define HAVE_LIBINPUT_CONFIG_ACCEL_PROFILE_CUSTOM 0
#define HAVE_LIBINPUT_CONFIG_DRAG_LOCK_ENABLED_STICKY 0
#define HAVE_LIBINPUT_SWITCH_KEYPAD_SLIDE 0
#define HAVE_LIBINPUT_CONFIG_SCROLL_CIRCULAR 0
#define HAVE_LIBINPUT_CONFIG_TAP_MAP_LRN 0
#define HAVE_LIBINPUT_SWITCH_CAMERA_LENS_COVER 0
CONF
cp "$B/include/config.h" "$G/config.h"
WLP="$(pkg-config --variable=pkgdatadir wayland-protocols)"
for xml in "$WLP/stable/xdg-shell/xdg-shell.xml" "$WLP/staging/cursor-shape/cursor-shape-v1.xml" \
           "$WLP/unstable/xdg-output/xdg-output-unstable-v1.xml" "$WLP/stable/tablet/tablet-v2.xml" \
           "$SRC/protocols/wlr-layer-shell-unstable-v1.xml"; do
  n="$(basename "$xml" .xml)"
  wayland-scanner private-code "$xml" "$G/$n-protocol.c"
  wayland-scanner client-header "$xml" "$G/$n-client-protocol.h"
done

printf '#define SYSCONFDIR "/etc"\n#define SWAY_VERSION "1.13-dev"\n' > "$G/sysconfdir.h"
INC="-I$SRC/include -I$G -include $G/sysconfdir.h -D_POSIX_C_SOURCE=200809L -DWLR_USE_UNSTABLE -Wno-unused-result"
PKG="$(pkg-config --cflags json-c wayland-client cairo pango pangocairo)"
LIBS="$(pkg-config --libs json-c wayland-client wayland-cursor cairo pango pangocairo libpcre2-8 lua5.4) -lm -lrt -lreadline"

COMMON=(common/list.c common/log.c common/loop.c common/stringop.c common/util.c common/ipc-client.c
        common/pango.c common/cairo.c common/gesture.c client/pool-buffer.c)
BAR=(swaybar/bar.c swaybar/config.c swaybar/i3bar.c swaybar/image.c swaybar/input.c swaybar/ipc.c
     swaybar/render.c swaybar/status_line.c)
NAG=(swaynag/config.c swaynag/types.c swaynag/swaynag.c swaynag/render.c)
PROTO=("$G"/*-protocol.c)   # scrollbar and scrollnag define render_frame each, so they are separate sets

# compile_group <dir> <flags...> -- sources on stdin-free arrays via $GROUP
compile_group() {
  local dir="$1"; shift
  local flags="$*"; mkdir -p "$dir"
  for f in "${GROUP[@]}"; do
    case "$f" in /*) src="$f" ;; *) src="$SRC/$f" ;; esac
    o="$(echo "${f#"$G/"}" | tr / _)"
    printf '%s\0%s\0' "$src" "$dir/${o%.c}.o"
  done | xargs -0 -n2 -P "$MAYHEM_JOBS" sh -c "$CC -c $flags $INC $PKG \"\$0\" -o \"\$1\""
}
compile_all() {  # compile_all <objroot> <flags...>
  local root="$1"; shift
  GROUP=("${COMMON[@]}" "${PROTO[@]}"); compile_group "$root/common" "$@"
  GROUP=("${BAR[@]}");                  compile_group "$root/bar" "$@"
  GROUP=("${NAG[@]}");                  compile_group "$root/nag" "$@"
}

# 1) the project's code, sanitized, DWARF 3
compile_all "$B/obj-fuzz" $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link
O="$B/obj-fuzz"
# lsan off hook + standalone driver object
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$B/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"

# 1b) sway/criteria.c: the compositor's criteria parser. Its headers pull in wlroots and the sway tree, so it
#     is compiled against the wlroots subproject's headers (the wlroots library itself is not built:
#     criteria_parse touches none of it); mayhem/criteria_stubs.c stands in for the matching-time state.
mkdir -p "$B/include/wlr" "$B/gen-server"
printf '#define WLR_VERSION_STR "0.21.0"\n#define WLR_VERSION_MAJOR 0\n#define WLR_VERSION_MINOR 21\n#define WLR_VERSION_MICRO 0\n#define WLR_VERSION_NUM ((0<<16)|(21<<8)|0)\n' > "$B/include/wlr/version.h"
for f in DRM_BACKEND LIBINPUT_BACKEND X11_BACKEND GLES2_RENDERER VULKAN_RENDERER GBM_ALLOCATOR XWAYLAND SESSION LIBSEAT XCB_ERRORS XCB_ICCCM; do
  echo "#define WLR_HAS_$f 0"; done > "$B/include/wlr/config.h"
for xml in "$WLP"/*/*/*.xml "$SRC"/subprojects/wlroots/protocol/*.xml "$SRC"/protocols/*.xml; do
  wayland-scanner server-header "$xml" "$B/gen-server/$(basename "$xml" .xml)-protocol.h" 2>/dev/null || true
done
SRVPKG="$(pkg-config --cflags wayland-server xkbcommon libpcre2-8 libinput pixman-1 lua5.4 libdrm)"
CRIT_INC="-I$B/include -I$B/gen-server -I$SRC/subprojects/wlroots/include"
mkdir -p "$B/obj-fuzz/crit"
for f in "$SRC/sway/criteria.c" "$SRC/mayhem/criteria_stubs.c"; do
  $CC -c $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link $INC $CRIT_INC $PKG $SRVPKG "$f" \
      -o "$B/obj-fuzz/crit/$(basename "$f" .c).o"
done

# 2) harnesses: fuzzer binary + -standalone reproducer each
build_h() {  # build_h <harness> <extra objs...>
  local h="$1"; shift
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 $LIB_FUZZING_ENGINE $INC $CRIT_INC $PKG $SRVPKG "$SRC/mayhem/$h.c" \
      "$O"/common/*.o "$@" "$B/lsan_off.o" $LIBS -o "$SRC/$h"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 $INC $CRIT_INC $PKG $SRVPKG "$SRC/mayhem/$h.c" "$B/standalone_main.o" \
      "$O"/common/*.o "$@" "$B/lsan_off.o" $LIBS -o "$SRC/$h-standalone"
}
build_h fuzz_stringop
build_h fuzz_ipc_reply
build_h fuzz_status_line "$O"/bar/*.o
build_h fuzz_swaynag_config "$O"/nag/*.o
build_h fuzz_criteria "$O"/crit/*.o

# 3) the test oracle: project's NORMAL flags, no sanitizers (two binaries: scrollbar and scrollnag
#    cannot be linked together)
compile_all "$B/obj-norm" -O1 $COVERAGE_FLAGS
N="$B/obj-norm"
$CC -O1 $COVERAGE_FLAGS -DSELFTEST_BAR $INC $PKG "$SRC/mayhem/selftest.c" "$N"/common/*.o "$N"/bar/*.o $LIBS -o "$SRC/scroll_selftest_bar"
$CC -O1 $COVERAGE_FLAGS -DSELFTEST_NAG $INC $PKG "$SRC/mayhem/selftest.c" "$N"/common/*.o "$N"/nag/*.o $LIBS -o "$SRC/scroll_selftest_nag"
