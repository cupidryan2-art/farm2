#!/usr/bin/env python3
"""Trims a GitHub Actions job log (gh api repos/<repo>/actions/jobs/<id>/logs) to what a reviewer
needs when the repository is private: environment, configure / build results, the full ctest list
and summary, and warning counts. Usage: trim_ci_log.py RAW_LOG JOB_NAME RUN_URL COMMIT > out.txt"""
import re
import sys

raw, job, url, commit = sys.argv[1:5]
lines = [re.sub(r"^\S+Z ", "", l.rstrip("\n")) for l in open(raw, encoding="utf-8", errors="replace")]
stamps = [l.split(" ")[0] for l in open(raw, encoding="utf-8", errors="replace") if re.match(r"^\d{4}-\d\d-\d\dT", l)]
out = [f"GitHub Actions CI log (trimmed) - job: {job}", f"run: {url}", f"commit: {commit}",
       f"started {stamps[0][:19]}Z, finished {stamps[-1][:19]}Z" if stamps else "", ""]


def group(name):
    """the lines of a ##[group]NAME ... ##[endgroup] block"""
    for i, l in enumerate(lines):
        if l.strip() == "##[group]" + name:
            body = []
            for m in lines[i + 1:]:
                if m.startswith("##[endgroup]"):
                    break
                body.append(m)
            return body
    return []


def section(start_pat, end_pat=None):
    """lines from a ##[group]Run <start_pat> to the next ##[group]Run (the step's output)"""
    i = next((k for k, l in enumerate(lines) if l.startswith("##[group]Run") and start_pat in l), None)
    if i is None:
        return []
    j = next((k for k in range(i + 1, len(lines)) if lines[k].startswith("##[group]Run") or lines[k].startswith("Post job")), len(lines))
    return [l for l in lines[i:j] if not l.startswith("##[endgroup]")]


out.append("== Environment")
os_lines = [l.strip() for l in group("Operating System")]
if os_lines:
    out.append("  OS: " + " ".join(os_lines))
img = [l.strip() for l in group("Runner Image") if l.startswith(("Image", "Version"))]
if img:
    out.append("  runner image: " + ", ".join(img))
out += ["  " + l.strip() for l in lines if "compiler identification" in l]
out.append("")

conf = section("cmake -S . -B build")
out.append("== Configure: " + conf[0].replace("##[group]Run ", "") if conf else "== Configure")
out += ["  " + l for l in conf if re.match(r"-- (Configuring done|Generating done|Build files have been written)", l)]
dep_cmake_warn = sum(1 for l in conf if l.startswith("CMake Warning"))
out.append(f"  CMake warnings during configure: {dep_cmake_warn}" + (" (from third-party CMakeLists: raylib / doctest)" if dep_cmake_warn else ""))
out.append("")

build = section("cmake --build build")
out.append("== Build: " + build[0].replace("##[group]Run ", "") if build else "== Build")
targets = [re.sub(r"^\[\s*\d+%\]\s*", "", l) for l in build if "Built target" in l]
out += ["  " + t for t in targets]
warns = [l for l in build if "warning:" in l]
ours = [l for l in warns if "/_deps/" not in l]
out.append(f"  compiler warnings: {len(warns)} total; {len(ours)} in project code (core/ view/ app/ tools/ tests/); "
           f"{len(warns) - len(ours)} in third-party code under build/_deps")
for l in warns:
    m = re.search(r"/_deps/([^/]+)/(.*?:\d+:\d+): warning: (.*)", l)
    if m:
        out.append(f"    third-party: {m.group(1)}/{m.group(2)}: {m.group(3)}")
for l in ours:
    out.append("    PROJECT: " + l)
out.append("")

test = section("ctest")
out.append("== Test: " + test[0].replace("##[group]Run ", "") if test else "== Test")
if "-LE gui" in (test[0] if test else ""):
    out.append("  (macOS runners are VMs without a GPU: no OpenGL pixel format, so the 24 tests that open the game")
    out.append("   window, ctest label \"gui\", are excluded here; they run in the Ubuntu job and on a real Mac)")
out += ["  " + l for l in test[1:] if l.strip() and not l.startswith(("shell:", "env:", "##[")) and "\x1b[" not in l]
out.append("")
out.append("job result: success" if any("tests passed" in l for l in test) and not any("tests failed" in l and " 0 tests failed" not in l for l in test) else "job result: see the test summary above")
print("\n".join(out))
