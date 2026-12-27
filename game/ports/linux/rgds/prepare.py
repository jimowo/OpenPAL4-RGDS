"""Prepare Windows host tools and the ARM64 link dependencies. Python 3.12+."""
import hashlib
import subprocess
import sys
import tarfile
from pathlib import Path

repo = Path(__file__).resolve().parents[4]
dest = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else repo.parent / "deps"
dest.mkdir(exist_ok=True, parents=True)

def fetch(url, name, digest=None):
    path = dest / name
    if not path.exists():
        temp = path.with_suffix(path.suffix + ".part")
        subprocess.run(["curl.exe", "-fsSL", "--retry", "3", url, "-o", str(temp)], check=True)
        temp.replace(path)
    if digest and hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Bad checksum for {path}")
    return path

host = fetch("https://registry.npmjs.org/glslang-validator-prebuilt-predownloaded/-/"
             "glslang-validator-prebuilt-predownloaded-0.0.2.tgz", "gl.tgz",
             "6aab5d7194e3d75b065aef39b9a255d0ce4490526fe753d2031564a1936cb136")
with tarfile.open(host) as archive:
    archive.extract("package/bin/glslangValidator.exe", dest, filter="data")

for pkg in [
    "a/alsa-lib/libasound2-dev_1.2.8-1+b1",
    "a/alsa-lib/libasound2_1.2.8-1+b1",
    "m/mpv/libmpv-dev_0.35.1-4",
    "m/mpv/libmpv2_0.35.1-4",
]:
    deb = fetch(f"https://deb.debian.org/debian/pool/main/{pkg}_arm64.deb",
                pkg.split("/")[-1] + "_arm64.deb")
    subprocess.run(["tar.exe", "-xf", str(deb), "data.tar.xz"], cwd=dest, check=True)
    with tarfile.open(dest / "data.tar.xz") as archive:
        for member in archive:
            if member.isfile() and (member.name.endswith(".h") or ".so." in member.name):
                existing = dest / member.name
                if existing.is_file() and existing.read_bytes() == archive.extractfile(member).read():
                    continue
                archive.extract(member, dest, filter="data")
sys.path[:0] = [str(repo/"launcher/ports/linux"), str(repo/"tools/portable")]
import hd_ui
pin = hd_ui.pin()
version = pin["version"]
ui = fetch(f"https://github.com/betesla/OpenPAL4/releases/download/hd-ui-v{version}/"
           f"OpenPAL4-HD-UI-{version}.zip", "ui.zip", pin["sha256"])
target = dest / f"hd-ui-{version}"
print(target if target.is_dir() else hd_ui.install(ui, dest))
