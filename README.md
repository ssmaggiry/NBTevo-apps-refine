# NBTevo Apps Refine

BMW NBT EVO (iDrive 6, ID6) 헤드유닛용 커스텀 앱 모음입니다.
대상: NBT EVO, QNX 6.5 ARMv7, 화면 1440 × 540 (BMW G30 540i 2018년식, 펌웨어 Y24073J에서 확인)

| 앱 | 폴더 | 최신 버전 |
|---|---|---|
| 택시 미터기 (TaxiMeter) | [`source/taxi-meter/`](source/taxi-meter/) | [v1.8.0](../../releases/tag/taxi-meter-v1.8.0) |
| MHD+ Suite Refine (MhdMaps) | [`source/mhd-suite-refine/`](source/mhd-suite-refine/) | [v1.5.4](../../releases/tag/mhd-suite-refine-v1.5.4) |
| CPA Refine (CarPlay 길 안내 → HUD, **G30 전용**) | (배포본만) | [v1.3.5](../../releases/tag/cpa-refine-v1.3.5) |

## 설치는 Windows 인스톨러로
[Releases](../../releases)의 **`NBTevo-Installer.exe`** 하나로 앱 설치·업데이트·이전 버전으로 롤백·제거·헤드유닛 재시작, 원하는 버전을 PC·USB에 저장(USB 업데이트용)까지 할 수 있습니다.
ENET 케이블을 연결하고 Bavarian SSH로 SSH를 연 뒤 실행하세요. 루트 비밀번호는 자동으로 입력하고, 새로 릴리즈된 버전은 자동으로 목록에 나옵니다.
→ 사용법: [`installer/README_ko.md`](installer/README_ko.md)

아래의 SSH·USB 방법도 그대로 쓸 수 있습니다.

> ⚠️ 헤드유닛에 SSH 루트로 파일을 넣는 비공식 수정입니다. 문제가 생겨도 책임지지 않으며, 본인 차에서 본인 책임으로 사용하세요.

## 택시 미터기
한국 택시 미터기처럼 요금·거리·시간을 보여 주는 장난용 앱입니다. 차속은 진단 통로로 1초에 한 번 읽고, 드라이브 모드(SPORT 계열)에 따라 할증을 자동으로 켤 수 있습니다.

v1.8.0부터 헤드유닛을 꺼도 마지막 요금·거리·시간을 기억하고, 다시 켜서 **운행 시작**을 누르면 그 요금에서 이어 갑니다. 처음부터 다시 세려면 운행을 끝낸 뒤 운행 버튼 오른쪽의 **요금 리셋**을 누릅니다(운행 중에는 흐리게 보이고 동작하지 않음).

### 내려받기
[`releases/taxi-meter/`](releases/taxi-meter/) 또는 [Releases](../../releases)에서 `taxi-meter-v<버전>.zip`을 받아 압축을 풉니다. 안에는 다음이 들어 있습니다.
```
TaxiMeter/      앱 파일
SHA256SUMS      파일 검사 목록
README_ko.txt   설치·업데이트 안내
```

### 처음 설치 (인스톨러 또는 SSH)
인스톨러: [연결] → 택시 미터기 [설치] → [헤드유닛 재시작]. 직접 할 때는:
1. 헤드유닛 SSH를 엽니다 (HMI 쪽 hu-omap에 접속).
2. `TaxiMeter/` 폴더를 통째로 `/var/opt/hmi/data/ID5/Plugins/`에 복사합니다 (WinSCP 등).
3. `chmod 755 /var/opt/hmi/data/ID5/Plugins/TaxiMeter/shift-deck-qnx`
4. 주차 상태에서 볼륨 노브를 길게 눌러 iDrive를 재시작합니다. My Vehicle 메뉴에 택시 미터기가 생깁니다.

### 업데이트 (USB)
1. 압축을 푼 폴더를 이름 그대로 USB(FAT32 또는 exFAT)에 복사합니다.
2. 택시 화면 > OPTIONS > 설정 > **USB에서 업데이트 설치**
3. `Installed v…`가 뜨면 주차 상태에서 볼륨 노브를 길게 눌러 재시작합니다.

- 앱은 USB 맨 위부터 두 단계 아래 폴더까지 찾아보고, 여러 버전이 있으면 가장 높은 버전을 설치합니다.
- 모든 파일의 SHA-256, ARM 실행 파일, manifest를 확인한 뒤에만 교체합니다. 실패하면 아무것도 바뀌지 않고, 이전 버전은 `PluginBackups/`에 남습니다.
- **v1.7.1 이하에서 처음 올릴 때만** 폴더 이름을 `TaxiMeter_update`로 바꿔 USB 맨 위에 넣으세요.

### 삭제
인스톨러의 [제거], 또는 SSH로 `/var/opt/hmi/data/ID5/Plugins/TaxiMeter` 폴더를 지우거나 옮긴 뒤 iDrive를 재시작합니다.

### 빌드
공개 QNX 6.5 툴체인([luka-dev/qnx65-armv7-toolchain](https://github.com/luka-dev/qnx65-armv7-toolchain), GCC 4.9)으로 빌드합니다. Releases의 zip은 개발 저장소에서 빌드해 확인한 것입니다. PC에서 직접 빌드하는 방법과 기능 설명은 [`source/taxi-meter/README_ko.md`](source/taxi-meter/README_ko.md)를 보세요.

## MHD+ Suite Refine
[iDriveDeck](https://github.com/inotbarnacle/iDriveDeck)의 MHD+ Suite(`MhdMaps`)를 고친 플러그인입니다. 한 화면에서 맵 1~4, 배기 밸브(AUTO → ON → OFF), 맥스쿨링(OFF ↔ ON)을 바로 누를 수 있습니다. DME가 승인했을 때만 타일이 바뀌고, 마지막 맵을 기억해 재시동 후에도 그대로 보여 줍니다.

**v1.5.4부터 단독 설치됩니다.** 차에 명령을 보내는 프로그램 2개(`mhd-maps-qnx`, `exhaust-flap-worker-qnx`)를 iDriveDeck 원본 소스(MIT)로 직접 빌드해 함께 넣었기 때문에 iDriveDeck이 없어도 됩니다. iDriveDeck이 설치된 차에서는 그 MHD+ Suite 자리를 대신합니다(다른 iDriveDeck 앱은 그대로). 맵 전환은 해당 튠이 올라간 차에서만 동작합니다.

v1.5.4에서 바뀐 점:
- 화면을 쓸 수 있는 영역(가로 16~1243, 세로 11~465)까지 넓혀 타일이 커졌습니다.
- USB 업데이트에 성공하면 `PluginBackups/`에 바로 이전 버전 하나만 남기고 오래된 MhdMaps 백업은 지웁니다.

### 내려받기
[Releases](../../releases)에서 `mhd-suite-refine-v<버전>.zip`을 받아 압축을 풉니다(같은 파일이 [`releases/mhd-suite-refine/`](releases/mhd-suite-refine/)에 `-공개용` 이름으로도 있습니다).
```
MhdMaps/        앱 파일
SHA256SUMS      파일 검사 목록
README_ko.txt   설치·업데이트 안내
```

### 처음 설치 (인스톨러 또는 SSH)
인스톨러: [연결] → MHD+ Suite Refine [설치] → [헤드유닛 재시작]. 직접 할 때는:
1. `MhdMaps/` 폴더를 통째로 `/var/opt/hmi/data/ID5/Plugins/`에 복사합니다.
2. `chmod 755 /var/opt/hmi/data/ID5/Plugins/MhdMaps/mhd-maps-qnx /var/opt/hmi/data/ID5/Plugins/MhdMaps/exhaust-flap-worker-qnx`
3. 주차 상태에서 볼륨 노브를 길게 눌러 iDrive를 재시작합니다.

### 업데이트 (USB)
택시 미터기와 같습니다. 압축을 푼 폴더를 이름 그대로 USB에 넣고, **OPTIONS > MHD+ SUITE SETTING > USB에서 업데이트 설치**를 누릅니다. 같은 메뉴에서 최근 5번 시동분의 로그를 USB에 복사할 수도 있고, 맨 아래에 설치된 버전이 보입니다.

- v1.5.2 이하에서 올릴 때만 폴더 이름을 `MhdMaps_update`로 바꿔 USB 맨 위에 넣으세요.

### 삭제
인스톨러의 [제거], 또는 SSH로 `/var/opt/hmi/data/ID5/Plugins/MhdMaps` 폴더를 지우거나 옮긴 뒤 iDrive를 재시작합니다. iDriveDeck의 원래 MHD+ Suite로 돌리려면 원본 iDriveDeck 설치기로 다시 설치하세요.

### 소스와 빌드
소스는 [`source/mhd-suite-refine/`](source/mhd-suite-refine/)에 있습니다. 원본 iDriveDeck의 `mhd_maps.cpp`(MIT, 원본은 `src/mhd_maps.orig.cpp`)를 고친 것이고, 워커 2개는 iDriveDeck 소스를 바꾸지 않고 그대로 씁니다(`src/workers/UPSTREAM.md`). 헤더 로고는 상표 문제로 원본과 다른 그림으로 교체해 두었습니다.

택시 미터기와 같은 QNX 6.5 Docker 툴체인으로 빌드합니다. 배포되는 zip은 개발 저장소에서 GitHub Actions로 빌드해 확인한 것입니다.
```sh
cd source/mhd-suite-refine
sh tests/run.sh               # 로그·USB 업데이트 모듈 테스트 (gcc만 있으면 됨)
sh build_refine_docker.sh     # ARM 빌드(플러그인 + 워커 2개) → deploy/ = MhdMaps/ + SHA256SUMS + README_ko.txt
```
자세한 내용은 [`source/mhd-suite-refine/README_KO.md`](source/mhd-suite-refine/README_KO.md)를 보세요.

## CPA Refine (CarPlay 길 안내 → HUD)
> **BMW G30 전용** (NBTEvo_ID5_2403, 이더넷 KOMBI, 순정 HUD). 다른 차·다른 펌웨어에는 설치하지 마세요.

CarPlay 내비의 길 안내(회전 그림, 거리, 도로명)를 순정 HUD에 보여 주는 CarPlayMenu 플러그인입니다. 목적지 없이 달릴 때도 CarPlay 안내음(카메라·방지턱)이 나오고, 경로 안내가 없을 때는 HUD에 지금 듣는 곡(커버·곡목·아티스트·진행 바)을 보여 줍니다(HUD 위젯, 메뉴에서 끌 수 있음).
기반은 CPA_own v2.0(PirouetteFlip, 원본 st1ng nbtevo-carplay-advanced)이며, 라이선스는 PolyForm Noncommercial 1.0.0입니다(zip 안의 `LICENSE`, `NOTICE`). 판매 금지.

### 내려받기
[Releases](../../releases)에서 `cpa-refine-v<버전>.zip`을 받아 압축을 풉니다(같은 파일이 [`releases/cpa-refine/`](releases/cpa-refine/)에도 있습니다).
```
CPA_Refine_v1.3.5/
├─ plugin/              앱 파일
├─ carplay-advanced.sh  설치 스크립트
├─ SHA256SUMS, VERSION.txt, LICENSE, NOTICE
└─ README_ko.txt        설치·업데이트 안내
```

### 설치·업데이트
- 인스톨러(v1.2.0~): [연결] → CPA Refine [설치]. 설치 스크립트를 SSH로 실행합니다.
- USB: 압축을 푼 폴더를 그대로 USB 맨 위에 넣고, CarPlay를 연결한 상태에서 **Media/Radio > CarPlay Advanced > Update & Logs > USB에서 업데이트 설치**. 모든 파일을 SHA256SUMS와 비교한 뒤 설치하고, 성공하면 헤드유닛이 저절로 다시 시작합니다(주차 상태에서).
- 차에 CPA_own v1.7이 있을 때 처음 한 번만 폴더 이름을 `CPA_own_v1.8`로 바꿔 넣으세요.
- 자세한 메뉴 설명과 되돌리기 방법은 zip 안의 `README_ko.txt`를 보세요.

## 크레딧
화면·통신 공통 코드 일부와 MHD+ Suite Refine은 [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck)(MIT 라이선스)에서 가져왔습니다 → [`source/taxi-meter/LICENSE-iDriveDeck.txt`](source/taxi-meter/LICENSE-iDriveDeck.txt), [`source/mhd-suite-refine/LICENSE`](source/mhd-suite-refine/LICENSE)
