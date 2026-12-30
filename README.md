# NBTevo Apps Refine

BMW NBT EVO (iDrive 6, ID6) 헤드유닛용 커스텀 앱 모음입니다.
대상: NBT EVO, QNX 6.5 ARMv7, 화면 1440 × 540 (BMW G30 540i 2018년식, 펌웨어 Y24073J에서 확인)

| 앱 | 폴더 | 최신 버전 |
|---|---|---|
| 택시 미터기 (TaxiMeter) | [`source/taxi-meter/`](source/taxi-meter/) | [v1.8.7](../../releases/tag/taxi-meter-v1.8.7) |
| MHD+ Suite Refine (MhdMaps) | [`source/mhd-suite-refine/`](source/mhd-suite-refine/) | [v1.7.0](../../releases/tag/mhd-suite-refine-v1.7.0) |
| HUD Advanced (CarPlay 길 안내·단속카메라·RPM 게이지 → HUD, **G30 전용**) | 배포본만 ([`releases/hud-advanced/`](releases/hud-advanced/)) | [v1.2.8](../../releases/tag/hud-advanced-v1.2.8) · 테스트 중: [v1.2.10_Test](../../releases/tag/hud-advanced-v1.2.10_Test) · [지도정보 2026-12-28](../../releases/tag/hud-map-v2026.12.28) |
| CPA Refine (HUD Advanced의 이전 버전, 되돌리기용) | [`source/cpa-refine/`](source/cpa-refine/) | [v1.4.8](../../releases/tag/cpa-refine-v1.4.8) |
| DDU (Driver Display Unit, 레이싱 대시 화면) | 배포본만 ([`releases/ddu/`](releases/ddu/)) | [v1.1.2](../../releases/tag/ddu-v1.1.2) |

## 설치는 Windows 인스톨러로
[Releases](../../releases/tag/installer-v1.5.0)의 **`NBTevo-Installer-v1.5.0.zip`** 을 받아 압축을 풀고 `NBTevo-Installer.exe`를 실행하면, 이 파일 하나로 앱 설치·업데이트·제거·헤드유닛 재시작, 원하는 버전을 PC·USB에 저장(USB 업데이트용)까지 할 수 있습니다.
ENET 케이블을 연결하고 Bavarian SSH로 SSH를 연 뒤 실행하세요. 루트 비밀번호는 자동으로 입력하고, 새로 릴리즈된 버전은 자동으로 목록에 나옵니다.
→ 사용법: [`installer/README_ko.md`](installer/README_ko.md)

아래의 SSH·USB 방법도 그대로 쓸 수 있습니다.

> ⚠️ 헤드유닛에 SSH 루트로 파일을 넣는 비공식 수정입니다. 문제가 생겨도 책임지지 않으며, 본인 차에서 본인 책임으로 사용하세요.

## 설치·업데이트·삭제 (모든 앱 공통)

### 내려받기
[Releases](../../releases)에서 `<앱>-v<버전>.zip`을 받아 압축을 풉니다(같은 파일이 [`releases/`](releases/)에도 있습니다). 두 곳 모두 앱마다 최신 버전과 되돌리기용 이전 버전 하나만 둡니다. 안에는 앱 폴더, `SHA256SUMS`(파일 검사 목록), `README_ko.txt`(설치·업데이트 안내)가 들어 있습니다.

### 처음 설치
- **인스톨러**: [연결] → 앱 [설치] → [헤드유닛 재시작]. 네 앱 모두 됩니다(HUD Advanced는 인스톨러 v1.2.0부터).
- **직접 SSH로** (택시·MHD·DDU): 헤드유닛 SSH(HMI 쪽 hu-omap)를 열고, 플러그인 폴더를 통째로 `/var/opt/hmi/data/ID5/Plugins/`에 복사한 뒤(WinSCP 등) 실행 파일에 `chmod 755`를 하고, 주차 상태에서 볼륨 노브를 길게 눌러 iDrive를 재시작합니다. My Vehicle 메뉴에 앱이 생깁니다.
- HUD Advanced는 직접 할 때 폴더 복사가 아니라 zip 안의 설치 스크립트(`carplay-advanced.sh`)를 SSH로 실행합니다(인스톨러가 하는 일과 같음). 방법은 zip 안의 `README_ko.txt`에 있습니다.

### 업데이트 (USB)
1. 압축을 푼 폴더를 이름 그대로 USB(FAT32 또는 exFAT)에 복사합니다.
2. 앱 설정 메뉴의 **USB에서 업데이트 설치**를 누릅니다 (메뉴 위치는 아래 표).
3. 택시·MHD·DDU는 `Installed v…`가 뜨면 주차 상태에서 볼륨 노브를 길게 눌러 재시작합니다. HUD Advanced는 헤드유닛이 저절로 다시 시작합니다(주차 상태에서).

- 앱은 USB 맨 위부터 두 단계 아래 폴더까지 찾아보고, 여러 버전이 있으면 가장 높은 버전을 설치합니다.
- 모든 파일을 SHA-256으로 확인한 뒤에만 교체하고, 실패하면 아무것도 바뀌지 않습니다.
- 같은 메뉴에서 최근 시동분의 로그를 USB에 복사할 수 있고, 맨 아래에 설치된 버전이 보입니다.

### 삭제
택시·MHD·DDU는 인스톨러의 [제거], 또는 SSH로 `/var/opt/hmi/data/ID5/Plugins/<플러그인>` 폴더를 지우거나 옮긴 뒤 iDrive를 재시작합니다. HUD Advanced는 인스톨러 v1.4.1부터 [제거]로 지웁니다(앱의 제거 스크립트를 실행하고, 원본 파일 백업은 헤드유닛에 남습니다).

### 앱별 차이
| | 택시 미터기 | MHD+ Suite Refine | HUD Advanced | DDU |
|---|---|---|---|---|
| 앱 폴더 | `TaxiMeter` | `MhdMaps` | `plugin` (설치 스크립트가 넣음) | `DDU` |
| 실행 파일 (chmod 755) | 필요 없음 (v1.8.4까지는 `shift-deck-qnx`) | `mhd-maps-qnx`, `exhaust-flap-worker-qnx` | 설치 스크립트가 처리 | `ddu-worker-qnx`, `ddu-screen-qnx` |
| USB 업데이트 메뉴 | OPTIONS > 설정 | OPTIONS > MHD+ SUITE SETTING | Media/Radio > HUD Advanced > Update & Logs > USB 업데이트 | DDU Setting > Update & Logs |
| 옛 버전에서 처음 올릴 때만 | v1.7.1 이하: 폴더 이름을 `TaxiMeter_update`로 | v1.5.2 이하: 폴더 이름을 `MhdMaps_update`로 | CPA Refine: 메뉴 이름이 CarPlay Advanced. USB에서 CPA Refine 폴더를 지우고 할 것 | 없음 |

옛 버전용으로 이름을 바꾼 폴더는 USB 맨 위에 넣습니다.

## 택시 미터기
한국 택시 미터기처럼 요금·거리·시간을 보여 주는 장난용 앱입니다. 차속은 헤드유닛의 순정 화면 프로그램이 알려 주는 값을 받고(v1.8.7부터), 드라이브 모드(SPORT 계열)에 따라 할증을 자동으로 켤 수 있습니다.

v1.8.0부터 헤드유닛을 꺼도 마지막 요금·거리·시간을 기억하고, 다시 켜서 **운행 시작**을 누르면 그 요금에서 이어 갑니다. 처음부터 다시 세려면 **운행 중지**를 누른 뒤 운행 버튼 오른쪽의 **요금 리셋**을 누릅니다(운행 중에는 흐리게 보이고 동작하지 않음).

v1.8.7에서 바뀐 점(1.8.5, 1.8.6의 변경 포함):
- 차속과 RPM, 드라이브 모드를 차에 묻지 않고 헤드유닛의 순정 화면 프로그램에서 받습니다. 진단 통로를 쓰지 않아 다른 앱과 겹치지 않습니다.
- 메뉴에서 이 앱을 고르면 유니콘과 로고 그림이 미리보기로 나옵니다.
- 로그가 USB의 `logs/Taxi Meter Log/` 폴더로 복사됩니다.

v1.8.4에서 바뀐 점: 운행 버튼의 글자를 **운행 시작**, **운행 중지**로 맞췄습니다. 드라이브 모드 연동이 켜져 있으면, 스포츠로 달린 다음 컴포트로 시동을 걸 때 유니콘이 먼저 나왔다가 말로 바뀌던 것을 고쳤습니다.

v1.8.2에서 바뀐 점: 지난번에 차속을 받은 경로부터 연결해서, 두 번째로 열 때부터 차속이 더 빨리 잡힙니다. 운행 중에 차속이 끊겨도 말은 천천히 움직입니다(요금은 멈춤).

v1.8.1에서 바뀐 점: 설정 화면에 **유상 운송 금지 안내**(여객자동차 운수사업법 제90조)를 넣고 드라이브 모드 표시 줄을 뺐습니다. 로그는 최근 3번 시동분만 남기고, USB에 이미 있는 로그는 다시 복사하지 않습니다.

내려받기: [`releases/taxi-meter/`](releases/taxi-meter/) 또는 [Releases](../../releases)의 `taxi-meter-v<버전>.zip`. 설치·업데이트는 [위 공통 안내](#설치업데이트삭제-모든-앱-공통)를 따릅니다.

### 빌드
공개 QNX 6.5 툴체인([luka-dev/qnx65-armv7-toolchain](https://github.com/luka-dev/qnx65-armv7-toolchain), GCC 4.9)으로 빌드합니다. Releases의 zip은 개발 저장소에서 빌드해 확인한 것입니다. PC에서 직접 빌드하는 방법과 기능 설명은 [`source/taxi-meter/README_ko.md`](source/taxi-meter/README_ko.md)를 보세요.

## MHD+ Suite Refine
[iDriveDeck](https://github.com/inotbarnacle/iDriveDeck)의 MHD+ Suite(`MhdMaps`)를 고친 플러그인입니다. 한 화면에서 맵 1~4, 배기 밸브(AUTO → ON → OFF), 맥스쿨링(OFF ↔ ON)을 바로 누를 수 있습니다. DME가 승인했을 때만 타일이 바뀌고, 마지막 맵을 기억해 재시동 후에도 그대로 보여 줍니다.

**v1.5.4부터 단독 설치됩니다.** 차에 명령을 보내는 프로그램 2개(`mhd-maps-qnx`, `exhaust-flap-worker-qnx`)를 iDriveDeck 원본 소스(MIT)로 직접 빌드해 함께 넣었기 때문에 iDriveDeck이 없어도 됩니다. iDriveDeck이 설치된 차에서는 그 MHD+ Suite 자리를 대신합니다(다른 iDriveDeck 앱은 그대로). 맵 전환은 해당 튠이 올라간 차에서만 동작합니다.

v1.7.0에서 바뀐 점:
- **MHD Map Logging Mode** (OPTIONS > MHD+ SUITE SETTING 맨 윗줄): OBD에 꽂은 MHD 어댑터로 맵 로그를 찍는 동안 이 앱이 차에 아무것도 묻지 않게 합니다. DDU도 v1.1.2부터, 이 모드를 켜면 함께 멈춥니다. 켜 둔 동안 맵·배기·쿨링·폴트코드 버튼은 동작하지 않고, 재시동해도 켜져 있으니 직접 꺼야 합니다. 로그 기록이 끝나면 체크를 풀고 차를 잠가 15분 이상 재워 주세요.
- 다른 앱이나 하위 화면으로 넘어가는 동안 메뉴용 로고가 비치지 않게 했습니다.

v1.6.3에서 바뀐 점:
- 메뉴에서 이 앱을 고르면 로고 그림이 미리보기로 나옵니다. (12/28: 차에서 오른쪽으로 치우쳐 보여 그림 위치만 고친 파일로 바꿨습니다. 버전은 같습니다.)
- 폴트코드 지우기는 확인 화면 없이 [코드 지우기]를 5초 안에 두 번 누르는 방식입니다. 버튼에 커서만 올려도 확인 화면이 뜨던 것을 없앴습니다. 지우기 자체는 아직 되지 않습니다(아래 [알려진 문제](#mhd-suite-refine-170)).
- USB에 복사하는 로그와 저장한 폴트코드 파일이 USB의 `logs/MHD Suite Refine Log/` 폴더로 들어갑니다.

v1.6.2에서 바뀐 점:
- 폴트코드 지우기를 DME가 거부하면 OBD 표준 지우기도 시도하고, DME의 답을 단계마다 로그에 남깁니다. **실차에서는 이것도 거부되어 코드 지우기는 아직 되지 않습니다. 코드를 지울 때는 전용 진단기를 이용하세요.**
- 코드 읽기: DME가 첫 요청을 거부하면 다른 방식으로 다시 읽고, 답을 3.5초까지 기다립니다.

v1.6.1에서 바뀐 점:
- **DME Fault Code** 화면(OPTIONS > DME Fault Code): 엔진 폴트코드를 읽고 USB에 텍스트 파일로 저장합니다. iDriveDeck의 Engine Fault Codes 기능을 옮긴 것이라 그 앱이 없어도 됩니다. 설명은 340i에서 모은 영어 표라 없는 코드도 있습니다.
- 로그와 USB에 복사한 파일의 시각이 한국시간으로 나옵니다.
- 설정 화면의 버전 줄이 맨 아래에 있습니다.

v1.5.5에서 바뀐 점: 로그는 최근 3번 시동분만 남기고, USB에 이미 있는 로그는 다시 복사하지 않습니다. 2분이 안 되는 짧은 시동은 앞 로그를 밀어내지 않습니다.

v1.5.4에서 바뀐 점:
- 화면을 쓸 수 있는 영역(가로 16~1243, 세로 11~465)까지 넓혀 타일이 커졌습니다.
- USB 업데이트에 성공하면 `PluginBackups/`에 바로 이전 버전 하나만 남기고 오래된 MhdMaps 백업은 지웁니다.

내려받기: [Releases](../../releases)의 `mhd-suite-refine-v<버전>.zip`(같은 파일이 [`releases/mhd-suite-refine/`](releases/mhd-suite-refine/)에 `-공개용` 이름으로도 있음). 설치·업데이트·삭제는 [위 공통 안내](#설치업데이트삭제-모든-앱-공통)를 따릅니다. iDriveDeck의 원래 MHD+ Suite로 돌리려면 원본 iDriveDeck 설치기로 다시 설치하세요.

### 소스와 빌드
소스는 [`source/mhd-suite-refine/`](source/mhd-suite-refine/)에 있습니다. 원본 iDriveDeck의 `mhd_maps.cpp`(MIT, 원본은 `src/mhd_maps.orig.cpp`)를 고친 것이고, 워커는 iDriveDeck 소스를 바꾸지 않고 그대로 쓰되, 폴트코드 워커는 `mhd-maps-qnx` 안에 합쳐 빌드합니다(`src/workers/UPSTREAM.md`). 헤더 로고는 상표 문제로 원본과 다른 그림으로 교체해 두었습니다.

택시 미터기와 같은 QNX 6.5 Docker 툴체인으로 빌드합니다. 배포되는 zip은 개발 저장소에서 GitHub Actions로 빌드해 확인한 것입니다.
```sh
cd source/mhd-suite-refine
sh tests/run.sh               # 로그·USB 업데이트·폴트코드 테스트 (gcc, python3)
sh build_refine_docker.sh     # ARM 빌드(플러그인 + 워커 2개) → deploy/ = MhdMaps/ + SHA256SUMS + README_ko.txt
```
자세한 내용은 [`source/mhd-suite-refine/README_KO.md`](source/mhd-suite-refine/README_KO.md)를 보세요.

## HUD Advanced
> **BMW G30 전용** (NBTEvo_ID5_2403, 이더넷 KOMBI, 순정 HUD). 다른 차·다른 펌웨어에는 설치하지 마세요.

![HUD Advanced 화면](previews/hud-advanced.png)

CPA Refine의 다음 버전입니다. 설치하면 CPA Refine 자리에 들어갑니다.

- **길 안내**: CarPlay 내비의 안내를 순정 모양(OEM Style)이나 직접 그린 화면(Custom)으로 보여 줍니다.
- **단속카메라, 구간단속**: 종류와 남은 거리, 구간 평균속도를 보여 줍니다. CarPlay 없이도 되고, 지도정보 파일을 따로 넣어야 합니다. 소리는 없습니다.
- **RPM 게이지, 시프트 라이트**: 변속 레버가 S나 M일 때, 또는 항상.
- **정보 표시**: 날짜, 시각, 온도, 도착 시각, 부스트, 유온 등에서 네 개까지.
- **곡 정보**: CarPlay 곡과 차의 라디오·USB·블루투스.
- 목적지 없이 달릴 때의 CarPlay 안내음(안심주행)도 그대로 들어 있습니다.

HUD 위젯은 처음에 모두 꺼져 있습니다. 메뉴의 HUD 위젯에서 켜세요. 순정 내비의 경로 안내는 끄고 쓰세요(화면이 겹칩니다).

**CPA Refine에서 올릴 때**: 버전 번호를 새로 시작해서 1.2.8이 CPA Refine 1.4.8보다 새 것입니다. USB로 올릴 때는 USB에서 CPA Refine 폴더를 지우세요(차가 번호 높은 쪽을 설치합니다). 인스톨러에서는 버튼이 "이 버전으로 롤백"으로 보이지만 그대로 누르면 됩니다.

**CPA Refine 1.4.8로 되돌리기**: [CPA Refine 1.4.8](../../releases/tag/cpa-refine-v1.4.8)의 zip을 받아 인스톨러의 [zip 파일로 설치…]로 넣거나, 그 폴더 하나만 USB에 두고 설치합니다.

### 지도정보 (단속카메라·구간단속·동 이름)
[지도정보 릴리즈](../../releases/tag/hud-map-v2026.12.28)에서 `HUD_Map_2026-12-28.zip`을 받아, 안의 `HUD_Map_2026-12-28` 폴더를 USB에 넣고 메뉴 Update & Logs > USB 업데이트 > **지도정보 업데이트**를 누릅니다. 앱을 먼저 설치하세요. 앱을 업데이트해도 지도정보는 남습니다. 자료의 출처와 조건(**비상업용**)은 그 릴리즈 안내에 있습니다.

내려받기: [Releases](../../releases)의 `hud-advanced-v<버전>.zip`(같은 파일이 [`releases/hud-advanced/`](releases/hud-advanced/)에도 있음). 메뉴 설명은 zip 안의 `README_ko.txt`에 있습니다. 라이선스는 PolyForm Noncommercial 1.0.0이고(zip 안의 `LICENSE`, `NOTICE`) 판매할 수 없습니다.

## CPA Refine (HUD Advanced의 이전 버전)
HUD Advanced에서 되돌릴 때 쓰도록 1.4.8을 남겨 두었습니다. 인스톨러 목록에는 나오지 않습니다.

> **BMW G30 전용** (NBTEvo_ID5_2403, 이더넷 KOMBI, 순정 HUD). 다른 차·다른 펌웨어에는 설치하지 마세요.

CarPlay 내비의 길 안내(회전 그림, 거리, 도로명)를 순정 HUD에 보여 주는 CarPlayMenu 플러그인입니다. 목적지 없이 달릴 때도 CarPlay 안내음(카메라·방지턱)이 나오고, 경로 안내가 없을 때는 HUD에 지금 듣는 곡(커버·곡목·아티스트·진행 바)을 보여 줍니다(HUD 위젯, 메뉴에서 끌 수 있음). v1.4.1부터는 스포츠 모드에서 RPM 게이지와 시프트 라이트로 바뀝니다(메뉴에서 끄거나 항상 켤 수 있음, 레드존 4500~7000 선택).
기반은 CPA_own v2.0(PirouetteFlip, 원본 st1ng nbtevo-carplay-advanced)이며, 라이선스는 PolyForm Noncommercial 1.0.0입니다([`LICENSE`](source/cpa-refine/LICENSE), [`NOTICE`](source/cpa-refine/NOTICE)). 판매 금지.

내려받기: [Releases](../../releases)의 `cpa-refine-v<버전>.zip`(같은 파일이 [`releases/cpa-refine/`](releases/cpa-refine/)에도 있음). 인스톨러의 [zip 파일로 설치…]나 USB로 설치합니다. 메뉴 설명과 되돌리기 방법은 zip 안의 `README_ko.txt`를 보세요.

v1.4.8에서 바뀐 점:
- 차선이 7개 이상인 길에서 길 안내와 HUD 위젯이 꺼지던 문제를 고쳤습니다(차에서는 아직 확인하지 못함).
- 메뉴에서 **안전 모드**를 풀 수 있습니다(Update & Logs 맨 아래 버전 줄). 켜진 지 1분 안에 꺼지거나 재시작되는 일이 두 번 이어지면 안전 모드로 들어갑니다.
- 메뉴에서 **이전 버전으로 되돌리기**를 할 수 있습니다(같은 자리). 헤드유닛에 보관된 바로 이전 버전을 USB 없이 다시 설치합니다. 1.4.6으로 되돌리면 그 버전에는 이 메뉴가 없어 USB로 다시 올려야 합니다.
- 길 안내 중에 CarPlay가 다시 연결됐을 때 iPhone이 경로를 거두면 경로를 다시 요청합니다(iPhone이 답하는지는 아직 확인하지 못함).

소스와 빌드 방법: [`source/cpa-refine/`](source/cpa-refine/) (v1.4.8)

## DDU (Driver Display Unit)
![DDU 화면](previews/ddu.png)

엔진 값을 헤드유닛 전체 화면(1440 × 540)에 보여 주는 레이싱 대시입니다. My Vehicle > Driver Display Unit에서 엽니다. 차에서 값을 읽기만 하고 설정은 바꾸지 않습니다.

- RPM, 기어, 부스트, AFR, 토크, 레일압, 온도, 타이어 온도와 공기압, 앞뒤 구동력 배분을 한 화면에 보여 줍니다. PS와 구동력 배분은 계산한 추정값입니다.
- **시프트 라이트**: 레드존을 직접 고르거나 CPA Refine의 레드존을 따라갑니다. 깜빡임은 끌 수 있습니다.
- **MHD Suite 동기화**: MHD+ Suite Refine에서 마지막으로 바꾼 맵을 보여 줍니다. 없어도 DDU는 동작합니다.
- **안전 모드**: 시동 뒤나 화면을 연 뒤 1분 안에 헤드유닛이 다시 시작되는 일이 두 번 이어지면 전체 화면을 켜지 않습니다.
- 메뉴에서 USB 업데이트, 로그 복사(USB의 `logs/DDU Log`), 이전 버전으로 되돌리기를 할 수 있습니다.

v1.1.2에서 바뀐 점(1.0.5~1.1.1 시험판의 변경 포함):
- 변속 레버 위치(P R N D S M)를 기어 숫자 옆에 작게 보여 줍니다. 큰 숫자는 1~8단만 나옵니다.
- 타이어 온도 색은 25도 미만 파랑, 80도까지 초록, 넘으면 주황입니다. 공기압 숫자는 1.8 bar 미만이면 노랑, 3.2 bar 초과면 빨강입니다.
- MHD+ Suite Refine의 **MHD Map Logging Mode**를 켜면 차에 아무것도 묻지 않습니다. RPM, 기어, 시프트 라이트만 움직입니다.
- 전체 화면이 뜨기 전에는 값이 없는 같은 모양의 그림이 나옵니다. 화면을 넘길 때 로고나 옵션 메뉴가 비치던 것을 고쳤습니다.

내려받기: [Releases](../../releases)의 `ddu-v<버전>.zip`(같은 파일이 [`releases/ddu/`](releases/ddu/)에도 있음). 설치·업데이트는 [위 공통 안내](#설치업데이트삭제-모든-앱-공통)를 따릅니다. 참고한 코드와 글꼴의 라이선스는 zip 안의 `LICENSES/`에 있고, PolyForm Noncommercial 부분이 있어 상업적으로 쓸 수 없습니다.

## 아직 테스트하지 못한 것과 알려진 문제
2026-12-30까지의 실차(BMW G30 540i) 테스트 기준입니다.

### 택시 미터기 1.8.7
실차(BMW G30 540i, 펌웨어 Y24073J) 테스트를 마쳤습니다. 지금 알려진 문제는 없습니다.

- 차속을 헤드유닛의 순정 화면 프로그램에서 받습니다. 이 기능이 없는 다른 펌웨어에서는 요금이 오르지 않을 수 있습니다(다른 차에서는 확인하지 못함).

### MHD+ Suite Refine 1.7.0
시험판 1.7.0_Test를 차에 설치해 USB 업데이트, 로그 복사, MHD Map Logging Mode 켜기를 주차 상태에서 확인했습니다. 맵 전환, 배기 밸브, 맥스쿨링, 코드 읽기와 USB에 저장은 1.6.2까지 확인한 것과 같습니다.

**아직 테스트하지 못한 것**
- 로깅 모드를 켠 채 MHD 어댑터로 로그를 찍는 것
- 폴트코드 지우기 버튼 두 번 누르기

**알려진 문제 (아직 고치지 않음)**
- **폴트코드 지우기가 되지 않습니다.** 실차(G30 540i)에서 [코드 지우기]를 누르면 DME가 지우기 명령을 모두 거부합니다(NRC 22). 엔진을 켰을 때도 껐을 때도 같았고, 원인은 확인 중입니다. 코드 읽기는 됩니다. **코드를 지울 때는 전용 진단기를 이용하세요.**
- 폴트코드 설명은 340i에서 모은 영어 표라, 표에 없는 코드는 `Description unavailable`로 나옵니다.

### HUD Advanced 1.2.10_Test (테스트 중)
PC 시험만 했고 실제 차에서는 아직 확인하지 못했습니다. 안정판은 1.2.8입니다. 바뀐 것과 설치 방법은 [릴리즈 안내](../../releases/tag/hud-advanced-v1.2.10_Test)에 있습니다. 인스톨러 목록에는 나오지 않습니다.

**아직 테스트하지 못한 것**
- 길 안내 시와 평시로 나눈 정보 표시, 새로 배치한 곡 화면, 아래 1.2.8의 "다음 버전에서 고칠 예정" 세 가지를 고친 것

### HUD Advanced 1.2.8
시험판 1.2.8_Test로 실차에서 주행했고 큰 문제는 없었습니다. 정식판은 버전 표시와 안내문만 다릅니다.

**아직 확인 기록이 없는 것**
- 구간단속 화면, 부스트(BST) 표시
- 차선이 7개 이상인 길
- MHD Map Logging Mode를 켠 동안의 HUD 화면, 메뉴의 "이전 버전으로 되돌리기"
- G30 540i가 아닌 차

**알려진 문제 (다음 버전에서 고칠 예정)**
- 정보 표시 줄에서 Rail처럼 자릿수가 바뀌는 값이 있으면, 그때마다 줄의 다른 값도 조금씩 움직입니다.
- 앨범 커버 옆 아티스트 이름의 끝 글자가 HUD 오른쪽 아래 구석에서 흐려져 안 보일 수 있습니다.
- 회전 바로 앞에서 안내를 받으면 거리 막대가 꽉 차지 않고 빈 채로 시작합니다.

**알려진 문제 (고칠 방법을 아직 모름)**
- 카카오내비로 안내받는 중에 시동을 껐다 켜면, CarPlay가 다시 연결된 뒤 경로가 나오지 않을 수 있습니다. 목적지를 다시 설정하세요.
- 카카오내비의 회전교차로는 그림만 나오고 나가는 방향은 표시되지 않습니다.

### CPA Refine 1.4.8
**아직 테스트하지 못한 것**
- 1.4.8에서 고친 것 모두 (PC 시험만 했습니다): 차선이 7개 이상인 길에서 길 안내가 꺼지지 않는지, Update & Logs 화면 맨 아래로 옮긴 버전 줄
- 메뉴의 "안전 모드 해제"와 "이전 버전으로 되돌리기"
- CarPlay가 연결될 때마다 생기는 짧은 로그가 주행 로그를 밀어내지 않는지 (1.4.6까지 있던 문제)
- 길 안내 중에 시동을 껐다 켰을 때 iPhone이 경로를 다시 보내 주는지 (아래 첫 번째 문제)

**알려진 문제 (아직 고치지 않음)**
- 카카오내비로 안내받는 중에 시동을 껐다 켜면, CarPlay가 다시 연결된 뒤 HUD에 경로 대신 곡 정보가 나올 수 있습니다. iPhone이 "경로 없음"을 보내기 때문이며, 왜 보내는지는 아직 모릅니다. 이 버전은 경로를 다시 요청하지만 iPhone이 답하는지는 확인하지 못했습니다. 목적지를 다시 찍자 돌아온 적이 있습니다. 다른 내비 앱은 확인하지 못했습니다.
- 카카오내비의 회전교차로는 그림만 나오고 나가는 방향은 표시되지 않습니다(카카오내비가 출구 각도를 보내지 않음).

### DDU 1.1.2
시험판 1.0.6_Test로 주행했고, 1.1.1_Test를 주차 상태에서 썼습니다. 비정상 종료는 없었습니다.

**아직 테스트하지 못한 것**
- 1.1.2에서 고친 것 (PC 시험만 했습니다): 화면을 넘길 때 오른쪽에 옵션 메뉴가 비치지 않는지
- 1.1에서 바뀐 것을 켠 채 주행하는 것
- 노크 보정값(Retard): 확인한 주행 내내 0이어서 맞는 값인지 모릅니다.
- G30 540i가 아닌 차

**알려진 문제 (아직 고치지 않음)**
- 헤드유닛 내부 통로가 바쁠 때 RPM을 뺀 값이 몇 초 끊겼다가 스스로 돌아옵니다(가장 길게 3.1초). 왜 바쁜지는 아직 모릅니다.

### 인스톨러 1.5.0
1.4.2로 실차에서 앱 제거, 이전 앱 폴더의 USB 백업, [헤드유닛 재시작]을 확인했습니다. 1.4.1까지는 [헤드유닛 재시작]이 되지 않으니 최신으로 업데이트하세요.

**아직 테스트하지 못한 것**
- 1.5.0에서 바뀐 것 (PC 시험만 했습니다): [zip 파일로 설치…]가 설치 전에 앱과 버전을 보여 줌, 저장소 토큰이 있는 PC에서 목록에 없는 앱 설치·제거
- CPA Refine 제거
- 백업된 앱 되살리기

**알려진 문제 (아직 고치지 않음)**
- USB에 백업할 때 파일 하나가 복사되지 않은 적이 있습니다(세 앱 가운데 하나, 원인은 아직 모름). 이때 이전 앱 폴더는 지워지지 않고 헤드유닛의 `PluginBackups`에 남습니다.

## 크레딧
화면·통신 공통 코드 일부와 MHD+ Suite Refine은 [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck)(MIT 라이선스)에서 가져왔습니다 → [`source/taxi-meter/LICENSE-iDriveDeck.txt`](source/taxi-meter/LICENSE-iDriveDeck.txt), [`source/mhd-suite-refine/LICENSE`](source/mhd-suite-refine/LICENSE)
