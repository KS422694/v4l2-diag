#!/usr/bin/env bash
# Run on a Linux test device. Only metadata goes to the report archive.
set -euo pipefail
tool=${1:?absolute path to v4l2_diag}
dev=${2:?video node}
root=${3:?new absolute output directory}
archive=${4:?new absolute tar.gz path}
test ! -e "$archive"
mkdir "$root"
cd "$root"
{
  uname -rm
  grep PRETTY_NAME /etc/os-release
  g++ --version | head -1
  cmake --version | head -1
  nproc
  "$tool" probe --device "$dev"
} >environment.txt
expect_rc() {
  local expected=$1 code=0
  shift
  "$@" || code=$?
  test "$expected" = "$code"
}
expect_rc 2 "$tool" run --device "$dev" --mode hold
expect_rc 3 "$tool" probe --device /dev/null
expect_rc 3 "$tool" probe --device /dev/v4l2-no-such-device
expect_rc 5 "$tool" run --device "$dev" --out /dev/null/blocked
# A real SIGINT while holding a frame. No shell background SIGINT inheritance.
python3 - "$tool" "$dev" <<'PY'
import subprocess,signal,sys,time
p=subprocess.Popen([sys.argv[1],"run","--device",sys.argv[2],"--duration","6",
                    "--mode","hold","--hold-ms","1500","--out","sigint"])
time.sleep(0.8)
p.send_signal(signal.SIGINT)
assert p.wait(timeout=5)==130
PY
printf 'trial,wall_s,cpu_s,peak_kib\n' >resources.csv
run() {
    local name=$1 seconds=$2
    shift 2
    date -u
    python3 - "$name" "$tool" run --device "$dev" --duration "$seconds" --out "$name" "$@" <<'PY'
import resource,sys,time,subprocess
t=time.monotonic()
child=subprocess.Popen(sys.argv[2:])
peak=0
while child.poll() is None:
    try:
        with open(f"/proc/{child.pid}/status") as status:
            for line in status:
                if line.startswith("VmHWM:"):
                    peak=max(peak,int(line.split()[1]))
    except (FileNotFoundError, ProcessLookupError):
        pass
    try:
        child.wait(timeout=0.05)
    except subprocess.TimeoutExpired:
        pass
if child.returncode:
    raise SystemExit(child.returncode)
wall=time.monotonic()-t
r=resource.getrusage(resource.RUSAGE_CHILDREN)
with open("resources.csv","a") as f:
    print(sys.argv[1],wall,r.ru_utime+r.ru_stime,peak or "NA",sep=",",file=f)
PY
}
run skip10 12 --mode skip --skip-every 10
for n in 2 4 8; do run "buffers$n" 10 --buffers "$n"; done
for i in 1 2 3; do
    run "baseline$i" 120
    run "hold$i" 120 --mode hold --hold-ms 50
done
tar -czf "$archive" .
echo "Results: $PWD"
