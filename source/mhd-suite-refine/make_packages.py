#!/usr/bin/env python3
"""Packs the MHD+ Suite Refine build into the two release zips (CLAUDE.md: 배포 구조, USB 업데이트 폴더).

  python3 make_packages.py <build dir> <out dir> [--public-logo PNG]

  python3 make_packages.py --readme <version>      (prints README_ko.txt; used by build_refine_docker.sh)

<build dir> is the Actions artifact's MhdMaps/ folder (libMhdMaps.so, the two workers, MhdMaps.xml,
MhdMaps.manifest, MhdMaps_ALL_Images.zip, VERSION). Two zips come out, both in the common layout
(MhdMaps/, SHA256SUMS, README_ko.txt; the unpacked folder goes onto the USB stick as it is):

  mhd-suite-refine-v<ver>.zip          개인용 (original logo)
  mhd-suite-refine-v<ver>-공개용.zip   공개용 (logo replaced with --public-logo)

v1.5.4: the MhdMaps_update/ copy is gone (the car's v1.5.2 takes the folder once it is renamed MhdMaps_update, see
the README); the workers are in the package, so MhdMaps runs without iDriveDeck.
"""
import argparse, hashlib, io, os, shutil, sys, tempfile, zipfile

PLUGIN = "MhdMaps"
LOGO_ID = "56000.png"          # the top logo (630 x 66, RGBA), shown at x=315 y=12 (v1.5.4)
LOGO_W, LOGO_H = 630, 66
PREVIEW_ID = "56420.png"       # the menu's preview; the public package gets images/56420-public.png (no xHP logo)
PREVIEW_PUBLIC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "images", "56420-public.png")
WORKERS = ["mhd-maps-qnx", "exhaust-flap-worker-qnx"]
PLUGIN_FILES = ["libMhdMaps.so"] + WORKERS + ["MhdMaps.xml", "MhdMaps.manifest", "MhdMaps_ALL_Images.zip", "VERSION"]

README = """MHD+ Suite Refine ({ver}) - BMW NBT EVO (ID6) 헤드유닛용

iDriveDeck 없이 단독으로 설치된다 (v1.5.4부터 DME 명령 프로그램 2개를 함께 넣음).
iDriveDeck이 설치된 차에서도 그대로 쓸 수 있다.

이 폴더 구성
  MhdMaps\\        앱 파일 (헤드유닛 Plugins 폴더에 들어가는 폴더)
  SHA256SUMS      파일 검사용 목록
  README_ko.txt   이 안내문

[처음 설치 - SSH]
1. 헤드유닛 SSH를 연다. HMI 쪽(hu-omap)에 접속해야 한다.
2. WinSCP 등으로 MhdMaps 폴더를 통째로 /var/opt/hmi/data/ID5/Plugins/ 에 복사한다.
3. 실행 권한을 준다:
     chmod 755 /var/opt/hmi/data/ID5/Plugins/MhdMaps/mhd-maps-qnx /var/opt/hmi/data/ID5/Plugins/MhdMaps/exhaust-flap-worker-qnx
4. 주차 상태에서 볼륨 노브를 길게 눌러 iDrive를 재시작한다.

[업데이트 - USB]
1. 압축을 푼 이 폴더를 이름 그대로 USB(FAT32 또는 exFAT)에 복사한다.
   USB 맨 위에 압축을 바로 풀어도 된다. 다른 폴더 두 단계 아래까지는 찾는다.
2. MHD+ SUITE SETTING > "USB에서 업데이트 설치"를 누른다.
   USB에 여러 버전이 있으면 가장 높은 버전을 설치한다.
3. "Installed v..."가 뜨면 주차 상태에서 볼륨 노브를 길게 눌러 재시작한다.
   검사에 실패하면 아무것도 바뀌지 않는다. 바로 이전 버전 하나만 /var/opt/hmi/data/ID5/PluginBackups/ 에
   남고, 그보다 오래된 MhdMaps 백업은 지워진다 (v1.5.4부터).

  * 차에 v1.5.2 이하가 있을 때만: 폴더 이름을 MhdMaps_update 로 바꿔서 USB 맨 위에 넣는다.

[삭제 - SSH]
  /var/opt/hmi/data/ID5/Plugins/MhdMaps 폴더를 지우거나 다른 곳으로 옮긴 뒤 iDrive를 재시작한다.
"""


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def read_plugin(build):
    files = {}
    for name in PLUGIN_FILES:
        path = os.path.join(build, name)
        if not os.path.isfile(path):
            sys.exit("missing in build: " + name)
        with open(path, "rb") as f:
            files[name] = f.read()
    return files


def version_of(files):
    return files["VERSION"].decode().strip()


def replace_logo(images_zip, png):
    """Swap 56000.png and the preview 56420.png inside MhdMaps_ALL_Images.zip, keeping every other entry and its order."""
    from PIL import Image  # Pillow
    logo = Image.open(png).convert("RGBA")
    h = LOGO_H
    w = round(logo.width * h / logo.height)
    canvas = Image.new("RGBA", (LOGO_W, LOGO_H), (0, 0, 0, 0))
    canvas.paste(logo.resize((w, h), Image.LANCZOS), ((LOGO_W - w) // 2, 0), logo.resize((w, h), Image.LANCZOS))
    buf = io.BytesIO()
    canvas.save(buf, "PNG")
    new_png = buf.getvalue()
    if logo.size == (LOGO_W, LOGO_H):   # already the finished picture: as it is (pasting it again would thin its soft edges)
        with open(png, "rb") as f:
            new_png = f.read()
    with open(PREVIEW_PUBLIC, "rb") as f:
        new = {LOGO_ID: new_png, PREVIEW_ID: f.read()}
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(images_zip)) as zin, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zout:
        for name in new:
            if name not in zin.namelist():
                sys.exit("%s not in the image zip" % name)
        for info in zin.infolist():
            zout.writestr(info.filename, new.get(info.filename) or zin.read(info.filename))
    return out.getvalue()


def sums(entries, prefix):
    """SHA256SUMS lines for every file, paths relative to the SHA256SUMS' folder."""
    return "".join("%s  %s%s\n" % (sha256(data), prefix, name) for name, data in sorted(entries.items()))


def write_zip(path, entries):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in entries:
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3   # unix, so the workers keep their execute bit where it is honoured
            info.external_attr = (0o100755 if name.rsplit("/", 1)[-1] in WORKERS else 0o100644) << 16
            z.writestr(info, data)


def package(files, ver, out, logo, mark):
    new = dict(files)
    if logo:
        new["MhdMaps_ALL_Images.zip"] = replace_logo(files["MhdMaps_ALL_Images.zip"], logo)
    entries = [(PLUGIN + "/" + n, new[n]) for n in sorted(new)]
    entries.append(("SHA256SUMS", sums(new, PLUGIN + "/").encode()))
    entries.append(("README_ko.txt", README.format(ver=ver).encode("utf-8")))
    path = os.path.join(out, "mhd-suite-refine-v%s%s.zip" % (ver, mark))
    write_zip(path, entries)
    return path


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--readme":
        sys.stdout.write(README.format(ver=sys.argv[2]))
        return
    ap = argparse.ArgumentParser()
    ap.add_argument("build")
    ap.add_argument("out")
    ap.add_argument("--public-logo", help="PNG for the 공개용 top logo (any size; fitted to 630 x 66)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    files = read_plugin(a.build)
    ver = version_of(files)
    print("packages for MHD+ Suite Refine", ver)
    print(package(files, ver, a.out, None, ""))
    print(package(files, ver, a.out, a.public_logo, "-공개용"))


if __name__ == "__main__":
    main()
