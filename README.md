# NBTevo Apps Refine

BMW NBT EVO (iDrive 6, ID6) 헤드유닛용 커스텀 앱 모음입니다.
대상: NBT EVO, QNX 6.5 ARMv7, 화면 1440 × 540 (BMW G30 540i 2018년식, 펌웨어 Y24073J에서  만 확인)

| 앱 | 폴더 | 최신 버전 |
|---|---|---|
| 택시 미터기 (TaxiMeter) | [`source/taxi-meter/`](source/taxi-meter/) | [v1.8.7](../../releases/tag/taxi-meter-v1.8.7) · 테스트 중: [v1.9.1](../../releases/tag/taxi-meter-v1.9.1) |
| MHD+ Suite Refine (MhdMaps) | [`source/mhd-suite-refine/`](source/mhd-suite-refine/) | [v1.7.0](../../releases/tag/mhd-suite-refine-v1.7.0) |
| HUD Advanced (CarPlay 길 안내·단속카메라·RPM 게이지 → HUD, **G30 전용**) | 배포본만 ([`releases/hud-advanced/`](releases/hud-advanced/)) | [v1.3.3](../../releases/tag/hud-advanced-v1.3.3) · 테스트 중: [v1.4.2](../../releases/tag/hud-advanced-v1.4.2) · [지도정보 2026-12-28](../../releases/tag/hud-map-v2026.12.28) |
| DDU (Driver Display Unit, 레이싱 대시 화면) | 배포본만 ([`releases/ddu/`](releases/ddu/)) | [v1.1.4](../../releases/tag/ddu-v1.1.4) |
| Easy Access (문을 열면 운전석 시트를 뒤로, 타면 운전 위치로, **G30 메모리 시트 전용**) | 배포본만 ([`releases/easy-access/`](releases/easy-access/)) | [v1.0.0](../../releases/tag/easy-access-v1.0.0) |
| Custom Apps Manager (차량용, 1.0.2까지 이름은 USB Apps Installer: 차에서 USB로 앱 설치·백업·로그 복사) | 배포본만 ([`releases/app-installer/`](releases/app-installer/)) | [v1.0.2](../../releases/tag/app-installer-v1.0.2) · 테스트 중: [v1.0.4](../../releases/tag/app-installer-v1.0.4) |

## 설치는 NBTevo Installer for Windows로
Windows PC에서 쓰는 인스톨러입니다(차에서 USB로 설치하는 Custom Apps Manager와 다른 프로그램). [Releases](../../releases/tag/installer-v1.8.4)의 **`NBTevo-Installer-v1.8.4.zip`** 을 받아 압축을 풀고 `NBTevo-Installer.exe`를 실행하면, 이 파일 하나로 앱 설치·업데이트·제거·헤드유닛 재시작, 원하는 버전을 PC·USB에 저장(USB 업데이트용)까지 할 수 있습니다.
ENET 케이블을 연결하고 Bavarian SSH로 SSH를 연 뒤 실행하세요. 루트 비밀번호는 자동으로 입력하고, 새로 릴리즈된 버전은 자동으로 목록에 나옵니다.
→ 사용법: [`installer/README_ko.md`](installer/README_ko.md)

아래의 SSH·USB 방법도 그대로 쓸 수 있습니다.

> ⚠️ 헤드유닛에 SSH 루트로 파일을 넣는 비공식 수정입니다. 문제가 생겨도 책임지지 않으며, 본인 차에서 본인 책임으로 사용하세요.

## 설치·업데이트·삭제 (모든 앱 공통)

### 내려받기
[Releases](../../releases)에서 `<앱>-v<버전>.zip`을 받아 압축을 풉니다(같은 파일이 [`releases/`](releases/)에도 있습니다). 
두 곳 모두 앱마다 최신 버전과 되돌리기용 이전 버전 하나만 둡니다. 
안에는 앱 폴더, `SHA256SUMS`(파일 검사 목록), `README_ko.txt`(설치·업데이트 안내)가 들어 있습니다.

### 처음 설치
- **인스톨러**: [연결] → 앱 [설치] → [헤드유닛 재시작]. 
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



## 택시 미터기
한국 택시 미터기처럼 요금·거리·시간을 보여 주는 장난용 앱입니다. 차속은 헤드유닛의 순정 화면 프로그램이 알려 주는 값을 받고(v1.8.7부터), 드라이브 모드(SPORT 계열)에 따라 할증을 자동으로 켤 수 있습니다.

v1.8.0부터 헤드유닛을 꺼도 마지막 요금·거리·시간을 기억하고, 다시 켜서 **운행 시작**을 누르면 그 요금에서 이어 갑니다. 처음부터 다시 세려면 **운행 중지**를 누른 뒤 운행 버튼 오른쪽의 **요금 리셋**을 누릅니다(운행 중에는 흐리게 보이고 동작하지 않음).

v1.9.1(테스트 중)에서 바뀐 점:
- **할증 자동**: 심야는 한국 시각 22~04시에 저절로 켜지고(22~23시·02~04시 20 %, 23~02시 40 %), 시외는 운행을 시작한 시·군을 벗어나면 켜집니다. 버튼으로도 바꿀 수 있습니다.
- **드라이브 모드 연동**이 항상 켜져 있습니다. sports+ 버튼은 차에서 모드 신호가 오지 않을 때만 직접 고를 수 있습니다.
- 야간 버튼을 빼고 **할인**(요금 50 %, 1,000원 아래 버림)을 넣었습니다. 운행을 중지한 뒤에만 눌리고, 운행을 다시 시작하면 풀립니다.
- **요금 리셋**이 **리셋 후 시작**으로 바뀌어, 누르면 4,800원부터 바로 운행합니다.
- 시·군 경계는 국토교통부 법정구역정보로 만들었습니다. 위치는 앱 안에서만 쓰고 로그에 남기지 않습니다.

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

> **BMW G30 전용** (NBTEvo_ID5_2403, 이더넷 KOMBI, 순정 HUD). 다른 차·다른 펌웨어에는 설치하지 마세요.

- **길 안내**: CarPlay 내비의 안내를 순정 모양(OEM Style)이나 직접 그린 화면(Custom)으로 보여 줍니다.
- **단속카메라, 구간단속**: 종류와 남은 거리, 구간 평균속도를 보여 줍니다. CarPlay 없이도 되고, 지도정보 파일을 따로 넣어야 합니다. 소리는 없습니다.
- **RPM 게이지, 시프트 라이트**: 변속 레버가 S나 M일 때, 스포츠 모드일 때, 또는 항상.
- **정보 표시**: 날짜, 시각, 온도, 도착 시각, 부스트, 유온 등에서 네 개까지.
- **곡 정보**: CarPlay 곡과 차의 라디오·USB·블루투스.
- 목적지 없이 달릴 때의 CarPlay 안내음(안심주행)도 그대로 들어 있습니다.

HUD 위젯은 처음에 모두 꺼져 있습니다. 메뉴의 "경로안내 HUD 설정"과 "일반주행 HUD 설정"에서 켜세요. 순정 내비의 경로 안내는 끄고 쓰세요(화면이 겹칩니다).


**이전 버전으로 되돌리기**: 인스톨러 목록에서 이전 버전을 골라 설치하거나, [Releases](../../releases)의 이전 버전 폴더 하나만 USB에 두고 설치합니다.

### 지도정보 (단속카메라·구간단속·동 이름)
[지도정보 릴리즈](../../releases/tag/hud-map-v2026.12.28)에서 `HUD_Map_2026-12-28.zip`을 받아, 안의 `HUD_Map_2026-12-28` 폴더를 USB에 넣고 메뉴 Update & Logs > USB 업데이트 > **지도정보 업데이트**를 누릅니다. 앱을 먼저 설치하세요. 앱을 업데이트해도 지도정보는 남습니다. 자료의 출처와 조건(**비상업용**)은 그 릴리즈 안내에 있습니다.

내려받기: [Releases](../../releases)의 `hud-advanced-v<버전>.zip`(같은 파일이 [`releases/hud-advanced/`](releases/hud-advanced/)에도 있음). 메뉴 설명은 zip 안의 `README_ko.txt`에 있습니다. 라이선스는 PolyForm Noncommercial 1.0.0이고(zip 안의 `LICENSE`, `NOTICE`) 판매할 수 없습니다. 원작과 참고한 저장소는 [크레딧](#크레딧)에 있습니다.

## DDU (Driver Display Unit)
![DDU 화면](previews/ddu.png)

엔진 값을 헤드유닛 전체 화면(1440 × 540)에 보여 주는 레이싱 대시입니다. My Vehicle > Driver Display Unit에서 엽니다. 차에서 값을 읽기만 하고 설정은 바꾸지 않습니다.

- RPM, 기어, 부스트, AFR, 토크, 레일압, 온도, 타이어 온도와 공기압, 앞뒤 구동력 배분을 한 화면에 보여 줍니다. PS와 구동력 배분은 계산한 추정값입니다.
- **시프트 라이트**: 레드존을 직접 고르거나 HUD Advanced의 레드존을 따라갑니다. 깜빡임은 끌 수 있습니다.
- **MHD Suite 동기화**: MHD+ Suite Refine에서 마지막으로 바꾼 맵을 보여 줍니다. 없어도 DDU는 동작합니다.
- **안전 모드**: 시동 뒤나 화면을 연 뒤 1분 안에 헤드유닛이 다시 시작되는 일이 두 번 이어지면 전체 화면을 켜지 않습니다.
- 메뉴에서 USB 업데이트, 로그 복사(USB의 `logs/DDU Log`), 이전 버전으로 되돌리기를 할 수 있습니다.

v1.1.4에서 바뀐 점(1.1.3 시험판의 변경 포함):
- 전체 화면이 서서히 밝아지고, 닫을 때도 서서히 어두워진 뒤 걷힙니다. 그 앞뒤로 보이는 "--" 화면은 어둡게 했고, 그 위에 뜨던 빨간 선택 테두리를 없앴습니다.
- HUD Advanced나 MHD+ Suite Refine이 없으면 설정의 "HUD와 동기화", "MHD Suite 동기화" 줄이 흐리게 나오도록 고쳤습니다.
- "HUD와 동기화"를 켜면 HUD Advanced(1.3.4부터)가 지금 쓰는 rpm에서 시프트 라이트가 켜지고 깜빡입니다. 오일이 차가우면 더 낮은 rpm입니다.

v1.1.2에서 바뀐 점(1.0.5~1.1.1 시험판의 변경 포함):
- 변속 레버 위치(P R N D S M)를 기어 숫자 옆에 작게 보여 줍니다. 큰 숫자는 1~8단만 나옵니다.
- 타이어 온도 색은 25도 미만 파랑, 80도까지 초록, 넘으면 주황입니다. 공기압 숫자는 1.8 bar 미만이면 노랑, 3.2 bar 초과면 빨강입니다.
- MHD+ Suite Refine의 **MHD Map Logging Mode**를 켜면 차에 아무것도 묻지 않습니다. RPM, 기어, 시프트 라이트만 움직입니다.
- 전체 화면이 뜨기 전에는 값이 없는 같은 모양의 그림이 나옵니다. 화면을 넘길 때 로고나 옵션 메뉴가 비치던 것을 고쳤습니다.

내려받기: [Releases](../../releases)의 `ddu-v<버전>.zip`(같은 파일이 [`releases/ddu/`](releases/ddu/)에도 있음). 설치·업데이트는 [위 공통 안내](#설치업데이트삭제-모든-앱-공통)를 따릅니다. 참고한 코드와 글꼴의 라이선스는 zip 안의 `LICENSES/`에 있고, PolyForm Noncommercial 부분이 있어 상업적으로 쓸 수 없습니다.

## Easy Access
> **시트를 실제로 움직이는 앱입니다. 전동 시트 작동 시 손·발 끼임 주의.** 메모리 시트가 있는 BMW G30 540i 한 대에서만 확인했습니다. 다른 차에는 설치하지 마세요. 뒷좌석에 사람이나 짐이 있으면 끄세요. 앱은 뒷좌석을 확인하지 못합니다.

![Easy Access 화면](previews/easy-access.png)

P에서 운전석 문을 열면 시트를 뒤로 밀어 내리기 쉽게 하고, 다시 타면 운전 위치로 돌려놓습니다. 메뉴는 차량 설정(Vehicle settings)의 좌석(Seat comfort) 바로 아래에 있고, 처음에는 꺼져 있습니다.

- **뒤로**: P에서 운전석 문을 열 때. 벨트를 매고 있으면 가지 않고, 문이 열린 채 벨트를 풀면 그때 갑니다.
- **앞으로**: 시동이 켜진 채 문을 닫을 때. 시동이 꺼져 있었으면 다음에 시동을 걸 때.
- **바로 멈춤**: 시트 앞뒤 버튼이나 메모리 버튼을 누를 때, 3 km/h 이상일 때, 시동을 거는 중, 앱을 끌 때, 시트가 답하지 않을 때.
- **안전 모드**: 켜진 지 1분 안에 헤드유닛이 다시 시작되는 일이 두 번 이어지면 시트 기능이 멈춥니다.
- OPTIONS > Log & Update에서 로그 복사(USB의 `logs/Easy Access Log`)와 USB 업데이트를 할 수 있습니다.

처음 쓸 때: 주차하고 뒷좌석을 비운 뒤 [앞으로], [뒤로]를 한 번씩 눌러 1 cm쯤 가고 스스로 멈추는지 먼저 확인하세요. 운전 자리에서 **운전위치 저장**, 뒤로 4~7 cm 간 자리에서 **하차위치 저장**을 체크하고 **Easy Access**를 켭니다.

내려받기: [Releases](../../releases)의 `easy-access-v<버전>.zip`(같은 파일이 [`releases/easy-access/`](releases/easy-access/)에도 있음). 설치·업데이트는 [위 공통 안내](#설치업데이트삭제-모든-앱-공통)를 따릅니다(실행 파일 `easy-access-qnx`에 chmod 755). 비상업용이며 출처는 zip 안의 `LICENSES/`에 있습니다. 화면의 시트 그림에 대한 권리는 BMW에 있습니다.

## 아직 테스트하지 못한 것과 알려진 문제
2026-12-30까지의 실차(BMW G30 540i) 테스트 기준입니다.

### 택시 미터기 1.8.7
실차(BMW G30 540i, 펌웨어 Y24073J) 테스트를 마쳤습니다. 지금 알려진 문제는 없습니다.

- 차속을 헤드유닛의 순정 화면 프로그램에서 받습니다. 이 기능이 없는 다른 펌웨어에서는 요금이 오르지 않을 수 있습니다(다른 차에서는 확인하지 못함).

### 택시 미터기 1.9.1 (테스트 중)
PC 시험만 했고 이 버전은 실제 차에서 아직 확인하지 못했습니다. 정식판은 1.8.7입니다. 바뀐 것은 [릴리즈 안내](../../releases/tag/taxi-meter-v1.9.1)에 있습니다.

**아직 테스트하지 못한 것**
- 달리면서 시외 할증이 켜지고 꺼지는 것, 23시·02시·04시에 심야 할증이 바뀌는 것, 할인, 리셋 후 시작

### MHD+ Suite Refine 1.7.0
시험판 1.7.0_Test를 차에 설치해 USB 업데이트, 로그 복사, MHD Map Logging Mode 켜기를 주차 상태에서 확인했습니다. 맵 전환, 배기 밸브, 맥스쿨링, 코드 읽기와 USB에 저장은 1.6.2까지 확인한 것과 같습니다.

**아직 테스트하지 못한 것**
- 로깅 모드를 켠 채 MHD 어댑터로 로그를 찍는 것
- 폴트코드 지우기 버튼 두 번 누르기

**알려진 문제 (아직 고치지 않음)**
- **폴트코드 지우기가 되지 않습니다.** 실차(G30 540i)에서 [코드 지우기]를 누르면 DME가 지우기 명령을 모두 거부합니다(NRC 22). 엔진을 켰을 때도 껐을 때도 같았고, 원인은 확인 중입니다. 코드 읽기는 됩니다. **코드를 지울 때는 전용 진단기를 이용하세요.**
- 폴트코드 설명은 340i에서 모은 영어 표라, 표에 없는 코드는 `Description unavailable`로 나옵니다.

### HUD Advanced 1.4.2 (테스트 중)
PC 시험만 했고 실제 차에서는 아직 확인하지 못했습니다. 정식판은 1.3.3입니다. 바뀐 것과 설치 방법은 [릴리즈 안내](../../releases/tag/hud-advanced-v1.4.2)에 있습니다.

**아직 테스트하지 못한 것**
- 띄어쓰기 없는 긴 영어 곡 제목이 두 줄로 나오는 것
- HUD가 켜진 직후 메뉴로 재시작해도 HUD 설정이 그대로 남는 것, 업데이트 뒤 "이전 버전으로 되돌리기"
- 유온 게이지(오일이 차가울 때 낮아지는 노란 구간과 시프트 라이트), 레드존 500 아래부터의 노란 구간
- OEM Style에서 단속카메라가 그림으로 나왔다가 순정 화면으로 돌아가는 것, Custom 길 안내의 다음 회전
- 길 안내 중 첫 줄의 새 자리, Tacho Meter 줄, 윗줄이 비었을 때의 시프트 라이트
- 눌러도 바뀌는 게 없는 메뉴 줄이 회색으로 보이는 것, 메뉴 버전 줄이 끝까지 보이는지
- DDU의 시프트 라이트가 HUD와 같은 rpm에서 켜지는지

### HUD Advanced 1.3.3
시험판 1.3.2를 차에 설치해 썼고, 거기서 나온 문제 하나를 고친 판입니다. 오래 주행한 기록은 아직 없습니다. 바뀐 것과 설치 방법은 [릴리즈 안내](../../releases/tag/hud-advanced-v1.3.3)에 있습니다. 되돌리기는 [1.3.0](../../releases/tag/hud-advanced-v1.3.0)입니다.

**아직 확인 기록이 없는 것**
- 1.3.3에서 고친 것 (PC 시험만 했습니다): 지금 고를 수 없는 메뉴 줄(경로안내를 껐을 때의 OEM Style과 Custom, Live Data를 네 개 골랐을 때의 나머지)이 비활성화되어 보이는지
- 이동식 단속카메라, 회전 거리를 iPhone 숫자 그대로 보여 주는 것, 길 안내 중 RPM 게이지의 새 규칙
- 구간단속 화면, 부스트(BST) 표시
- 차선이 7개 이상인 길
- MHD Map Logging Mode를 켠 동안의 HUD 화면, 메뉴의 "이전 버전으로 되돌리기"
- G30 540i가 아닌 차

**알려진 문제 (다음 버전에서 고칠 예정)**
- 메뉴 맨 아래 버전 줄의 끝 글자가 잘립니다.

**알려진 문제 (원인을 아직 모름)**
- 경로안내를 하는데 HUD에 곡 정보만 나온 적이 있습니다(1.3.1).

**알려진 문제 (고칠 방법을 아직 모름)**
- 카카오내비로 안내받는 중에 시동을 껐다 켜면, CarPlay가 다시 연결된 뒤 경로가 나오지 않을 수 있습니다. 목적지를 다시 설정하세요.
- 카카오내비의 회전교차로는 그림만 나오고 나가는 방향은 표시되지 않습니다(카카오내비가 출구 각도를 보내지 않음).


### DDU 1.1.4
실제 차에서 테스트했습니다(2027년 1월 2일): 빨간 선택 테두리 없이 전체 화면이 서서히 켜지고 걷히는 것, OPTIONS를 누를 때와 후진할 때 넘어가는 것.

**아직 테스트하지 못한 것**
- 다른 앱이 없을 때 동기화 줄이 차에서 흐리게 나오는지
- 시프트 라이트가 HUD와 같은 rpm에서 켜지는지 (HUD Advanced 1.3.4부터 필요)

### DDU 1.1.2
시험판 1.0.6_Test로 주행했고, 1.1.1_Test를 주차 상태에서 썼습니다. 비정상 종료는 없었습니다.

**아직 테스트하지 못한 것**
- 1.1.2에서 고친 것 (PC 시험만 했습니다): 화면을 넘길 때 오른쪽에 옵션 메뉴가 비치지 않는지
- 1.1에서 바뀐 것을 켠 채 주행하는 것
- 노크 보정값(Retard): 확인한 주행 내내 0이어서 맞는 값인지 모릅니다.
- G30 540i가 아닌 차

**알려진 문제 (아직 고치지 않음)**
- 헤드유닛 내부 통로가 바쁠 때 RPM을 뺀 값이 몇 초 끊겼다가 스스로 돌아옵니다(가장 길게 3.1초). 왜 바쁜지는 아직 모릅니다.

### Easy Access 1.0.0
시험판 0.2.1~0.2.3으로 실제 차에서 썼습니다(2027년 1월 2일, 주차 상태): 문과 시동에 따른 자동 이동, 벨트 규칙, 위치 저장, 화살표, 메모리 버튼을 누르면 멈추는 것, 로그 복사, USB 업데이트. 마지막 로그에서는 약 8 cm를 끊기지 않고 오갔고, 저장한 위치와의 차이는 2~3 mm 이내였습니다(1칸을 0.5 mm로 본 어림값).

**아직 테스트하지 못한 것**
- 1.0.0에서 바뀐 것 (PC 시험만 했습니다): 화면을 열면 커서가 "Easy Access" 체크박스에서 시작하는 것, 줄 이름
- 안전 모드, 3 km/h 이상에서 멈추는 것
- PC 인스톨러로 차에 설치하기
- G30 540i가 아닌 차

**알려진 점**
- 옆구리 쿠션(볼스터)이 움직이는 동안에는 차가 시트 명령을 받지 않아, 문을 연 뒤 4초쯤 늦게 갈 수 있습니다.

### Custom Apps Manager 1.0.4 (차량용, 테스트 중)
PC 시험만 했고 실제 차에서는 아직 확인하지 못했습니다. 정식판은 1.0.2(이름 USB Apps Installer)입니다. 바뀐 것과 설치 방법은 [릴리즈 안내](../../releases/tag/app-installer-v1.0.4)에 있습니다.

**아직 테스트하지 못한 것**
- 이름을 Custom Apps Manager로 바꾼 것, ConnectedDrive 메뉴 줄 앞의 아이콘 (줄이 안 보이면 PC 인스톨러로 1.0.2를 다시 설치하면 돌아옵니다)
- OPTIONS > Log & Update의 "모든 앱 로그를 USB에 복사" (다른 앱의 로그 폴더 읽기, HUD Advanced에 로그 복사 맡기기)
- 재부팅 안전장치 (켜진 지 1분 안에 두 번 연속 꺼지면 안전 모드, 또 꺼지면 앱을 끔)
- 짧게 줄인 한글 안내 줄

### USB Apps Installer 1.0.2 (차량용)
1.0.0과 1.0.1로 실차에서 메뉴 열기, USB에서 앱 업데이트(DDU), 자체 업데이트, 전체 백업, 재시작, 로그 복사를 확인했습니다.

**아직 테스트하지 못한 것**
- 1.0.2에서 바뀐 것: USB 목록과 설치된 앱 목록에서 빈 줄을 뺀 것, 전체 백업에서 잠깐 생겼다 없어지는 파일을 건너뛰는 것
- 차에 없는 새 앱 설치, 이전 버전으로 되돌리기, 삭제, 앱만 백업, OPTIONS의 "USB에서 업데이트 설치"
- PC 인스톨러로 차에 설치하기 (PC 시험만 했습니다)

### NBTevo Installer for Windows 1.8.4
1.4.2로 실차에서 앱 제거, 이전 앱 폴더의 USB 백업, [헤드유닛 재시작]을 확인했습니다.

**아직 테스트하지 못한 것**
- 1.8.4에서 바뀐 것 (PC 시험만 했습니다): 창 이름을 NBTevo Installer for Windows로 바꿈, 앱 목록에 차량용 USB Apps Installer 추가, 앱에 들어 있는 스크립트(`.ksh`)도 실행 권한을 붙여 설치
- 1.8.3에서 바뀐 것 (PC 시험만 했습니다): HUD Advanced 지도정보를 [다운로드] 탭에서 [설치] 탭의 HUD Advanced 칸 안으로 옮김, 남아 있던 `CPA Refine` 이름을 HUD Advanced로 바꿈
- 1.8.2에서 바뀐 것 (PC 시험만 했습니다): 버전 목록에서 `공개 릴리즈` 같은 출처를 빼고 번호만 나옴
- 1.8.1에서 바뀐 것 (PC 시험만 했습니다): 시험판은 목록에서 번호 뒤에 `_Test`가 붙고 정식판은 번호만 나옴, [빌드(미검증) 보기] 칸을 뺌
- 1.8.0에서 바뀐 것 (PC 시험만 했습니다): 버전마다 `테스트 중`과 `정식`을 표시. 테스트 중인지는 이름이 아니라 GitHub 릴리즈의 `Pre-release` 표시로 구분하며, 모든 앱에 똑같이 적용
- 1.7.0에서 바뀐 것 (PC 시험만 했습니다): HUD Advanced 지도정보를 [다운로드] 탭에서 USB로 저장
- 1.6.0에서 바뀐 것 (PC 시험만 했습니다): 테스트 중인 버전(`_Test`)이 정식판보다 새것이면 목록에 `테스트 중`으로 나옴
- 1.5.0에서 바뀐 것 (PC 시험만 했습니다): [zip 파일로 설치…]가 설치 전에 앱과 버전을 보여 줌, 저장소 토큰이 있는 PC에서 목록에 없는 앱 설치·제거
- HUD Advanced 제거
- 백업된 앱 되살리기

**알려진 문제 (아직 고치지 않음)**
- USB에 백업할 때 파일 하나가 복사되지 않은 적이 있습니다(세 앱 가운데 하나, 원인은 아직 모름). 이때 이전 앱 폴더는 지워지지 않고 헤드유닛의 `PluginBackups`에 남습니다.

## 크레딧
이 앱들은 아래 분들의 작업 위에서 만들었습니다. 감사합니다. 라이선스 전문과 파일별 출처는 각 zip과 소스 폴더의 `LICENSE`, `NOTICE`, `UPSTREAM.md`에 있습니다.

### 원작 (코드를 가져와 고친 것)
| 앱 | 원작 | 라이선스 |
|---|---|---|
| 택시 미터기 | [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck) (ID6 Apps contributors): 화면·통신 공통 코드 일부 | MIT ([전문](source/taxi-meter/LICENSE-iDriveDeck.txt)) |
| MHD+ Suite Refine | [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck): MHD+ Suite(`MhdMaps`), Engine Fault Codes, 차에 명령을 보내는 프로그램 | MIT ([전문](source/mhd-suite-refine/LICENSE)) |
| HUD Advanced | [nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced) (st1ng) → [CPA_own v2.0](https://github.com/PirouetteFlip/bmw-evo-id6-carplay-advanced-6wb) (PirouetteFlip, G 시리즈 부분은 대구ll오사방) | PolyForm Noncommercial 1.0.0 ([전문](source/cpa-refine/LICENSE), [NOTICE](source/cpa-refine/NOTICE)) |
| DDU | [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck): 차와 통신하는 코드, 화면 표시 코드. 워커와 화면은 BoostDeck·ShiftDeck을 참고해 새로 작성 | MIT (zip 안의 `LICENSES/`) |
| Easy Access | [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck): 차와 통신하는 코드. 시트 프로그램과 메뉴는 새로 작성 | MIT (zip 안의 `LICENSES/`) |

HUD Advanced의 바탕이 된 이전 소스는 [`source/cpa-refine/`](source/cpa-refine/)에 있습니다. 인스톨러의 헤드유닛 재시작 파일(`libcpreboot.so`)도 이 소스에서 빌드한 것이고 같은 라이선스입니다.

### 함께 쓴 코드와 자료
| 저장소 | 쓴 곳 | 라이선스 |
|---|---|---|
| [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) (nanaisu) | HUD: 이더넷 계기판 통신, HUD 그림 전송. DDU: 화면 표시용 헤더. Easy Access: 플러그인 헤더 | PolyForm Noncommercial 1.0.0 |
| [NEXTHUD](https://github.com/G30-ID6/NEXTHUD) (G30-ID6) | HUD: 그림 전송 코드, 위젯 동작 방식, RPM 막대 움직임. HUD·DDU: 헤드유닛에서 차량 값(CDS)을 받는 방법 | PolyForm Noncommercial 1.0.0 |
| [NBT_NEXT_Custom](https://github.com/jisu6862-cyber/NBT_NEXT_Custom) (jisu6862-cyber) | HUD: 단속카메라·구간단속 자료와 그 형식, 도로에 맞는 카메라를 찾는 방법 | PolyForm Noncommercial 1.0.0 |
| [stb](https://github.com/nothings/stb) (Sean Barrett) | HUD·DDU: 그림 파일 읽기(`stb_image.h`) | 퍼블릭 도메인 / MIT |
| [Go crypto](https://github.com/golang/crypto), [Go sys](https://github.com/golang/sys) | 인스톨러: SSH 연결 | BSD 3-Clause |

### 방법과 정보를 참고한 저장소
코드를 그대로 넣지 않고 방법, 주소, 형식을 참고했습니다.

**HUD Advanced**
- [bmw-evo-id6-carplay-no-destination-voice](https://github.com/PirouetteFlip/bmw-evo-id6-carplay-no-destination-voice) (PirouetteFlip, CC BY-NC-SA 4.0): 목적지 없이 달릴 때의 CarPlay 안내음(안심주행)
- [NBT-AAD USB Tools](https://github.com/Yalozo/nbt-aad-usb-tools) (Yalozo, MIT): 설치 전 확인 항목
- [WaylandAce/mib2q-carplay-rgi](https://github.com/WaylandAce/mib2q-carplay-rgi), [luka-dev/mib2q-carplay-rgi](https://github.com/luka-dev/mib2q-carplay-rgi): iPhone 길 안내 데이터의 형식
- [BMW-iDrive6-CarPlay-HUD](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD) (ftojke): G30 계기판 통신
- [IDriveConnectKit](https://github.com/BimmerGestalt/IDriveConnectKit) (BimmerGestalt, [hzercher 사본](https://github.com/hzercher/IDriveConnectKit)): 차량 값(CDS)의 이름
- 대전ll리페어맨 님 (네이버 카페): USB 업데이트와 로그 방식

**MHD+ Suite Refine**
- [bmw-unified-db](https://github.com/gediz/bmw-unified-db) (gediz): 폴트코드 설명
- [dds-owldrive-mg1](https://github.com/mygse/dds-owldrive-mg1) (DDS Performance, MIT): 헤드유닛이 요청을 거부했을 때의 처리

**DDU**
- [dds-owldrive-mg1](https://github.com/mygse/dds-owldrive-mg1) (DDS Performance, MIT): 엔진 값의 주소와 계산식
- [m550-analyzer](https://github.com/strulock/m550-analyzer) (strulock, MIT): 엔진 토크, 타이어 값의 주소
- [ediabasx-docs-sgbd](https://github.com/emdzej/ediabasx-docs-sgbd) (emdzej): 부스트 액추에이터 값의 주소
- [B58 DME 주소 모음](https://thesecretingredient.neocities.org/bmw/dme/b58) (GitHub이 아닌 웹 페이지)

**Easy Access**
- [idrive-apps](https://github.com/pllanaio/idrive-apps) (pllanaio, 문서 CC BY-NC, 코드 PolyForm Noncommercial 1.0.0): 시트 명령과 주소, 움직일 때의 안전 규칙

**HUD Advanced의 원작이 밝힌 참고 저장소와 기여자**
- [ghackt/Carplay-advanced-installer](https://github.com/ghackt/Carplay-advanced-installer), [bugfinderx/Carplay-advanced-installer](https://github.com/bugfinderx/Carplay-advanced-installer): 원작의 이후 버전과 수정
- [MINI-Custom-App-Installer](https://github.com/shinjy0720/MINI-Custom-App-Installer) (shinjy0720, 서울ll뮈헴), [nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) (JayJay3071), [clusterhud-service](https://github.com/st1ng/clusterhud-service) (st1ng), [LIVI](https://github.com/f-io/LIVI) (f-io), [Mapbox Navigation SDK for iOS](https://github.com/mapbox/mapbox-navigation-ios) (Mapbox)
- 네이버 카페 "BMW 코딩 배움터"의 대구ll오사방 님, 울산ll푸른산 님, 그리고 [FreZZZeR](https://github.com/FreZZZeR) 님

### 개발 도구와 글꼴
- [qnx65-armv7-toolchain](https://github.com/luka-dev/qnx65-armv7-toolchain) (luka-dev): QNX 6.5 빌드 환경
- [IDEmu](https://github.com/herrbimmer/IDEmu) (herrbimmer): PC에서 화면 확인, MOST 신호 이름
- [nbt-evo-toolkit](https://github.com/vandelayautollc/nbt-evo-toolkit) (vandelayautollc): 헤드유닛 오류 기록의 위치 등 문서
- 글꼴(SIL Open Font License 1.1): [Barlow](https://github.com/jpt/barlow) (DDU), Noto Sans CJK KR (HUD·택시), Russo One (HUD)

지도정보에 쓴 공공데이터의 출처는 [지도정보 릴리즈](../../releases/tag/hud-map-v2026.12.28) 안내에 있습니다.
빠졌거나 틀린 출처가 있으면 [Issues](../../issues)로 알려 주세요.

이 프로젝트는 BMW, Apple, MHD 및 위 저장소의 제작자와 제휴하거나 보증을 받은 것이 아닙니다. 상표는 각 소유자의 것입니다.
