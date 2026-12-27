"""Builds the bench from the last build's .obj files and runs scripts on it. See README.md.

  python tools/bench/run.py [script ...] [--lang ru] [--preset BrassAutomaton] [--no-build] [--jobs 3]

Everything it makes goes to build/bench/ (not in git): a copy of data/, a player's folder of its own for each
script, the pictures. The real player's folder is never touched.
"""
import argparse, concurrent.futures, os, pathlib, re, shutil, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[1]
BUILD = REPO / "build"
OBJ = BUILD / "EleriumUI.dir" / "Release"
OUT = BUILD / "bench"


def vcvars():
    if os.environ.get("VCVARSALL"):
        return os.environ["VCVARSALL"]
    where = pathlib.Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    root = subprocess.run([str(where), "-latest", "-products", "*", "-property", "installationPath"], capture_output=True, text=True).stdout.strip()
    return str(pathlib.Path(root) / "VC/Auxiliary/Build/vcvarsall.bat")


def tlog(name):
    return (OBJ / "EleriumUI.tlog" / name).read_text("utf-16")


def options():
    """The compiler's and the linker's options, as the last build wrote them down."""
    command = next(line for line in tlog("CL.command.1.tlog").splitlines() if line.startswith("/c ") and "/YU" in line.upper())
    command = re.sub(r'/F[od]"[^"]*"|/F[od]\S+|/analyze-?|/MP\S*', "", command)
    command = re.sub(r'\s(?:"[^"]*\.CPP"|\S+\.CPP)(?=\s|$)', "", command, flags=re.I)
    libs = [p for p in re.findall(r'"[^"]+\.LIB"|\S+\.LIB', next(line for line in tlog("link.command.1.tlog").splitlines() if "/OUT:" in line.upper()), re.I)
            if "IMPLIB" not in p.upper()]
    # some are written relative to the build folder
    return command, [f'"{BUILD / l}"' if (BUILD / l).exists() else f'"{l}"' for l in (p.strip('"') for p in libs)]


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    command, libs = options()
    shutil.copy(OBJ / "vc143.pdb", OUT / "bench.pdb")
    (OUT / "cl.rsp").write_text(f'{command} /Fo"bench.obj" /Fd"bench.pdb"', "utf-8")
    objs = [f'"{p}"' for p in sorted(OBJ.glob("*.obj"))]
    (OUT / "link.rsp").write_text("\n".join(["/OUT:bench.exe /NOLOGO /SUBSYSTEM:CONSOLE /MACHINE:X64 /DEBUG /MAP:bench.map bench.obj", *objs, *libs, "shell32.lib"]), "utf-8")
    toolset = os.environ.get("BENCH_TOOLSET", "14.44")
    (OUT / "make.bat").write_text(f'@echo off\ncall "{vcvars()}" x64 -vcvars_ver={toolset} >nul\ncl @cl.rsp "{HERE / "bench.cpp"}" || exit /b 1\nlink @link.rsp\n', "mbcs")
    r = subprocess.run(["cmd", "/c", str(OUT / "make.bat")], cwd=OUT, capture_output=True)
    if r.returncode:
        sys.exit((r.stdout + r.stderr).decode("cp866", "replace"))


def run(script, lang, preset):
    script = pathlib.Path(script).resolve()
    place = OUT / "runs" / script.stem
    if place.exists():
        shutil.rmtree(place)
    shutil.copytree(REPO / "data", place / "Data")
    (place / "User" / "Presets").mkdir(parents=True)
    # presets of one's own to look at: copies (BENCH_PRESETS=folder), never the files themselves
    if os.environ.get("BENCH_PRESETS"):
        for p in pathlib.Path(os.environ["BENCH_PRESETS"]).glob("*.json"):
            shutil.copy(p, place / "User" / "Presets")
    size = tuple(map(int, os.environ.get("BENCH_SCREEN", "1920x1080").split("x")))
    r = subprocess.run([str(OUT / "bench.exe"), str(script), lang, preset], cwd=place, capture_output=True, timeout=300)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    for raw in place.glob("*.raw"):
        from PIL import Image
        Image.frombytes("RGBA", size, raw.read_bytes()).convert("RGB").save(raw.with_suffix(".png"))
        raw.unlink()
    return script.name, r.returncode, text, place


def main():
    a = argparse.ArgumentParser()
    a.add_argument("scripts", nargs="*")
    a.add_argument("--lang", default="ru")
    a.add_argument("--preset", default="BrassAutomaton")
    a.add_argument("--no-build", action="store_true")
    a.add_argument("--jobs", type=int, default=3)
    a = a.parse_args()
    if not a.no_build:
        build()
    scripts = a.scripts or sorted((HERE / "scripts").glob("*.txt"))
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for name, code, text, place in pool.map(lambda s: run(s, a.lang, a.preset), scripts):
            good = code == 0 and "DONE" in text
            bad += not good
            print(f"== {name}: {'ok' if good else f'FAILED ({code})'}  {place}")
            print("\n".join("   " + l for l in text.splitlines() if not l.startswith("[") or not good))
    sys.exit(bad > 0)


if __name__ == "__main__":
    main()
