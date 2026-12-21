#!/bin/sh
# Headless smoke test: starts a private s9wm (2 outputs, pixman), drives it over IPC and checks the
# answers. Nothing touches a running session: own runtime dir, own HOME, own IPC socket.
#   smoke.sh <s9wm> <s9msg> <locker> <source dir>
set -u
S9WM=$1 MSG=$2 LOCKER=$3 SRC=$4
T=$(mktemp -d "${TMPDIR:-/tmp}/s9wm-smoke.XXXXXX")
fails=0
pid=
cleanup() {
	[ -n "$pid" ] && kill "$pid" 2>/dev/null && wait "$pid" 2>/dev/null
	rm -rf "$T"
}
trap cleanup EXIT INT TERM
ok() { printf 'ok    %s\n' "$1"; }
bad() { printf 'FAIL  %s\n' "$1"; fails=$((fails + 1)); }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

mkdir -p "$T/home/.config/s9wm" "$T/rt"
chmod 700 "$T/rt"
export HOME="$T/home" XDG_RUNTIME_DIR="$T/rt" XDG_CONFIG_HOME="$T/home/.config"
unset WAYLAND_DISPLAY DISPLAY S9WM_INSTANCE_SIGNATURE
export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=2 WLR_LIBINPUT_NO_DEVICES=1

# a plain config: no autostart, nothing from the user
CONF="$T/home/.config/s9wm/config.conf"
printf 'animations=0\n' >"$CONF"

# 1. the shipped configs parse cleanly
for c in "$SRC/assets/config.conf" "$SRC"/examples/*.conf; do
	[ -f "$c" ] || continue
	check "config parses: ${c#"$SRC"/}" '"$S9WM" -p -c "$c" >"$T/p.log" 2>&1'
done

# 2. start, wait for the ready signal
mkfifo "$T/ready"
"$S9WM" -c "$CONF" -r 3 3>"$T/ready" 2>"$T/s9wm.log" &
pid=$!
if ! timeout 15 head -c1 "$T/ready" >/dev/null; then
	bad "compositor starts"
	tail -20 "$T/s9wm.log"
	exit 1
fi
ok "compositor starts"
export S9WM_INSTANCE_SIGNATURE=$(ls "$T/rt"/s9wm-*.sock 2>/dev/null | head -1)
export WAYLAND_DISPLAY=$(cd "$T/rt" && ls wayland-* 2>/dev/null | grep -v lock | head -1)
check "IPC socket is private" '[ -S "$S9WM_INSTANCE_SIGNATURE" ]'
check "two outputs" '[ "$("$MSG" get all-monitors | grep -o "\"name\"" | wc -l)" -ge 2 ]'

# 3. tags
"$MSG" dispatch view,3 >/dev/null
check "view,3 makes tag 3 active" '"$MSG" get all-tags | tr -d " \n" | grep -q "\"index\":3,\"is_active\":true"'
"$MSG" dispatch view,1 >/dev/null

# 4. windows (foot, when installed)
if command -v foot >/dev/null; then
	foot -o 'main.font=monospace:size=8' sleep 30 >/dev/null 2>&1 &
	f1=$!
	for i in $(seq 40); do "$MSG" get all-clients | grep -q '"appid":"foot"' && break; sleep 0.1; done
	check "a window maps on tag 1" '"$MSG" get all-clients | tr -d " " | grep -q "\"tags\":\[1\]"'
	"$MSG" dispatch view,2 >/dev/null
	foot -o 'main.font=monospace:size=8' sleep 30 >/dev/null 2>&1 &
	f2=$!
	for i in $(seq 40); do [ "$("$MSG" get all-clients | grep -o '"appid":"foot"' | wc -l)" -ge 2 ] && break; sleep 0.1; done
	check "a second window maps on tag 2" '"$MSG" get all-clients | tr -d " " | grep -q "\"tags\":\[2\]"'
	kill $f1 $f2 2>/dev/null
	wait $f1 $f2 2>/dev/null
	for i in $(seq 40); do "$MSG" get all-clients | grep -q foot || break; sleep 0.1; done
	check "closed windows are gone" '! "$MSG" get all-clients | grep -q foot'
else
	echo "skip  windows (foot not installed)"
fi

# 5. the session lock: a crashed locker must leave the session locked
lockstate() { "$MSG" get lock | tr -d ' \n'; }
check "locker locks" '"$LOCKER" unlock >"$T/l1" && grep -q locked "$T/l1"'
check "clean unlock unlocks" 'lockstate | grep -q "\"locked\":false"'
"$LOCKER" crash >"$T/l2" 2>&1
sleep 0.3
check "crashed locker: still locked" 'lockstate | grep -q "\"locked\":true"'
check "crashed locker: no locker left" 'lockstate | grep -q "\"locker\":false"'
check "a new locker takes over and unlocks" '"$LOCKER" unlock >"$T/l3" && grep -q locked "$T/l3" && lockstate | grep -q "\"locked\":false"'
"$LOCKER" hold >"$T/l4" 2>&1 &
lp=$!
sleep 0.3
check "a second locker is refused while one holds" '"$LOCKER" unlock 2>/dev/null | grep -q finished'
kill $lp 2>/dev/null
wait $lp 2>/dev/null

# 6. still alive, then a clean exit
check "compositor still running" 'kill -0 $pid'
kill -TERM $pid
wait $pid
code=$?
pid=
check "clean exit (code $code)" '[ $code -eq 0 ] || [ $code -eq 143 ]'
check "no sanitizer reports" '! grep -q "ERROR: AddressSanitizer\|runtime error:" "$T/s9wm.log"'

[ $fails -eq 0 ] && echo "smoke: all passed" || { echo "smoke: $fails failed"; tail -30 "$T/s9wm.log"; }
exit $((fails > 0))
