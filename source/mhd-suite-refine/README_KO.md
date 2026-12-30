# MHD+ Suite Refine v1.7.0

설정 화면 맨 아래 줄은 `MHD+ Refine v1.6.3_build by burrow`, 시험판은 `MHD+ Refine v1.6.3_Test` (36자 제한 때문에 "Suite"를 뺌).

iDriveDeck의 MHD+ Suite(MhdMaps)를 수정한 버전입니다. 원본은 MIT 라이선스(ID6 Apps contributors)이며 LICENSE 파일을 함께 둡니다.

> **공개 사본 안내**: 이 폴더는 개발 저장소의 소스를 그대로 옮긴 것입니다. 단, 헤더 이미지(`images/56000.png`, `plugin/MhdMaps_ALL_Images.zip` 안의 `56000.png`)와 메뉴 미리보기(`56420.png`)는 공개용 그림으로 바꿔 두었습니다. 이 폴더로 빌드하면 공개용 배포본과 같은 화면이 나옵니다.

## 바뀐 점
- 메인 화면 한 장: 맵 1~4 타일, 배기 밸브 타일(AUTO → ON → OFF → AUTO), 맥스쿨링 타일(OFF↔ON)
- 시작: 밸브 AUTO / 맥스쿨링 OFF, 맵은 저장된 마지막 슬롯 (DME가 재시동해도 맵 슬롯을 유지하기 때문)
- 맵 저장 파일: MhdMapsData/last-map.txt (맵이 승인될 때마다 갱신)
- 저장 파일을 읽지 못하면: 맵 1 요청을 15초 간격으로 최대 2분(8번), 운전자가 맵을 직접 누르면 중단. 화면을 처음 열 때 맨 아래에 "DME 맵 설정을 불러올 수 없습니다. Map1으로 전환합니다." 알림 6초
- 저장 파일이 있으면 차에 아무 요청도 보내지 않음
- DME가 승인했을 때만 타일이 바뀜 (거부·무응답이면 그대로)
- 하단 상태 텍스트, 옵션 메뉴(Exhaust Flap, Max Cooling 하위 화면) 삭제
- 배기 밸브: AUTO=OEM(어두운 타일, 한쪽 배기구만 막힘 표시), ON=Force Open(오렌지 네온), OFF=Force Closed(빨간 네온, 양쪽 배기구 막힘 표시)
- 차량 명령 프로그램(mhd-maps-qnx, exhaust-flap-worker-qnx)은 iDriveDeck 원본 소스 그대로 (v1.5.4부터 직접 빌드해 함께 배포)

## v1.1 디자인
- 헤더: 개발 저장소 쪽은 MHD·xHP 로고, 이 공개 사본은 교체한 그림
- 선택된 맵·밸브 OPEN: 오렌지 네온 / 맥스쿨링 ON: 파란 네온 / 선택 안 됨: 어두운 타일
- 배기 밸브: 버튼 아이콘, 맥스쿨링: 팬(OFF 3날개·물결 2개, ON 6날개·물결 4개)
- 이미지 ID: 56000 헤더, 56101~56104 맵, 56111~56114 선택 맵, 56301/56302/56303 밸브(AUTO/ON/OFF), 56311/56312 쿨링, 56401 알림, 56411 폴트코드 목록 바탕, 56420 메뉴 미리보기
- 디자인만 바꿀 때는 MhdMaps_ALL_Images.zip만 교체하면 됨 (빌드 불필요)
- 헤더의 MHD·xHP 로고는 각 회사 상표라 공개 사본과 공개용 zip의 헤더에는 넣지 않음
  - v1.5.3부터 `make_packages.py --public-logo`로 헤더 이미지(56000)를 갈아 끼운 **공개용** zip을 따로 만든다. 개인용 zip은 원본 로고 그대로.

## 버전 규칙 (택시미터와 같음)
- x.y.z: 자잘한 수정은 z, 기능 추가는 y, 완전히 새로 만들면 x

## v1.7.0
1.7.0_Test에서 `_Test`만 뺀 정식판(12/30). 1.7.0_Test는 차에 설치해 업데이트, 로그 복사, 로깅 모드 켜기를 로그로 확인했다(12/30, 오류 없음).
- **MHD Map Logging Mode**: OPTIONS > MHD+ SUITE SETTING 맨 윗줄. OBD에 꽂은 MHD 어댑터로 맵 로그를 찍는 동안 우리 앱이 차에 아무것도 묻지 않게 한다. 체크하면 맵·배기·쿨링·폴트코드 버튼과 시동 때의 맵 1 요청이 모두 멈춘다(이미 보낸 요청 하나는 끝까지 감).
  - 순서: 시동 → 로그용 맵으로 전환 → 체크 → 어댑터 연결·로그 기록 → 직접 체크 풀기 → 차를 잠가 15분 이상 재우기(어댑터가 진단 게이트웨이를 쓴 뒤에는 재워야 풀릴 수 있음).
  - 상태 파일 `/var/opt/hmi/data/ID5/mhd_logging_mode`(있으면 켜짐, 내용은 안 봄). 재시동과 업데이트 뒤에도 남는다. HUD Advanced와 DDU도 이 파일을 보고 멈춘다(그 기능이 든 버전부터).
  - 켜져 있으면 첫 화면 맨 아래에 안내 줄(56438). 폴트코드 화면은 `MHD Map Logging Mode is on`.
- 설정 화면의 줄이 그림(56431~56437) 위에 빈 버튼을 얹은 방식으로 바뀜: 주황색 글자와 한글 안내 때문. 그림은 `tools/make_setting.py`로 그린다.
- `tests/test_mhd_plugin.cpp`: 플러그인 전체를 가짜 HMI(`tests/fake`)로 돌려, 켜져 있을 때 요청이 하나도 안 나가는지 본다.

## v1.6.4_Test
- 다른 앱이나 하위 화면으로 넘어가는 동안 메뉴용 로고 그림이 비치지 않게 했다: 로고는 이 앱의 화면이 모두 사라지고 0.7초 뒤에 돌아온다(`src/common/mhd_preview.h`).
- 로그에 `page in sight` / `page out of sight`를 적는다.
- PC 시험만 마침, 실차 확인 전.

## v1.6.3
- **메뉴 미리보기**: 메뉴에서 이 앱을 고르고 있을 때는 로고 그림(56420)만 보이고, 열면 원래 화면이 나온다.
- **코드 지우기를 두 번 누르기로**: 확인 화면을 없앴다. 처음 누르면 맨 윗줄에 `Press again to clear codes`가 뜨고, 5초 안에 다시 누르면 지우기를 보낸다. 안 누르면 원래 줄로 돌아온다. 전에는 버튼에 커서만 올려도 확인 화면이 미리보기로 떴다.
- USB에 복사하는 로그와 저장한 코드 파일이 USB의 `logs/MHD Suite Refine Log/`로 들어간다(모든 앱 공통, 전에는 USB 맨 위).
- 코드 지우기 자체는 그대로다: DME가 거부하는 문제는 고치지 않았다.
- PC 시험만 마침, 실차 확인 전.

## v1.6.2
1.6.2_Test에서 `_Test`만 뺀 정식판.
- **코드 지우기는 이 버전에서도 되지 않는다.** 실차 로그(12/26)에서 네 번 모두 DME가 아래 세 단계를 전부 거부했다(NRC 22, 엔진을 켰을 때와 껐을 때 모두). 코드를 지울 때는 전용 진단기를 쓴다. USB 업데이트, 코드 읽기, USB에 저장, 맵 전환은 정상.
- 코드 지우기: DME가 BMW 진단용 지우기(`14 FF FF FF`)를 거부하면 진단 세션을 바꿔 한 번 더(1.6.1까지와 같음), 그래도 거부하면 **OBD 표준 지우기(서비스 04)** 를 기본 세션에서 한 번 보낸다. 실차에서는 이것도 거부됐다.
- DME의 답을 단계마다 로그에 남긴다(`clear step: 14 FFFFFF, default session -> NRC 22`). 답이 없을 때는 다른 지우기를 더 보내지 않는다.
- 로그에 연결 종류(`link HSFZ` / `link MOST`)와, DME가 아니라 헤드유닛이 요청을 막았는지(`refused by head unit`)도 남긴다(OwlDrive 방식, MIT). 헤드유닛이 막았으면 DME가 받지 못한 것이라 표준 지우기를 이어서 보낸다.
- 코드 읽기: DME가 `19 02 AF`를 거부하면(NRC 31) `19 02 0C`로 다시 읽고, 답을 3.5초까지 기다린다(iDriveDeck 0.7.20).
- OBD 표준 지우기는 배출가스 자가진단 완료 기록도 초기화한다. 며칠 타면 다시 채워지지만, 자동차 검사 직전에는 쓰지 않는다.

## v1.6.1
- 설정 화면의 버전 줄이 다섯째 줄에 있던 것을 맨 아래 줄(여섯째)로: 안내 줄과 버전 줄 사이에 빈 줄 하나. 1.6.1_Test에서 `_Test`만 뺀 정식판.

## v1.6.0 (1.6.0_Test만)
- **DME Fault Code**: OPTIONS > DME Fault Code. iDriveDeck의 Engine Fault Codes 앱(`EngineCodes`) 기능을 옮겼다. 그 앱이 없어도 동작한다.
  - [코드 읽기]를 누를 때만 DME에서 읽는다. 한 번에 4개씩 코드·상태(Active / Stored / Pending)·설명(영어). 5개부터는 [다음 페이지]. 이 화면에는 OPTIONS가 없다.
  - [코드 지우기](맨 오른쪽, v1.6.3부터 5초 안에 두 번 누르기): DME의 고장 기록과 프리즈 프레임을 지우고 다시 읽는다. 되돌릴 수 없다. DME가 거부하면 이유를 보여 준다(주차, 시동 끄고 전원만 켠 상태에서).
  - 설명표(`src/common/dme_descriptions.h`)는 iDriveDeck이 340i에서 모은 것이라 없는 코드는 `Description unavailable`.
  - [USB에 저장]: 읽은 코드 전체(번호·상태·설명)와 읽은 시각(한국시간)을 USB의 `logs/MHD Suite Refine Log/DME_Fault_Code_<날짜>_<시각>.txt`로 저장. 먼저 코드를 읽어야 한다.
  - 읽은 코드는 로그에도 남는다.
- 명령 프로그램은 파일을 늘리지 않고 `mhd-maps-qnx` 안에 넣었다. v1.5.6 이하의 USB 업데이트가 모르는 파일이 든 패키지를 거부하기 때문이다.
- 실차 확인(12/26, 주인): 코드 지우기를 뺀 모든 기능 정상. **코드 지우기는 실차에서 되지 않음**(1.6.2까지, 원인 확인 중). 옛 `EngineCodes` 앱은 필요 없어지면 공개 인스톨러 [제거] 탭에서 지운다.

## v1.5.6
- 로그, USB로 복사한 로그 파일 이름, 백업 폴더 이름의 시각을 한국시간으로(`src/common/mhd_time.h`). 헤드유닛 시계가 UTC라 9시간 늦게 찍혔다(12/24 실차 로그에서 확인).

## v1.5.5
- 로그: 최근 3번 시동분만 남긴다(전에는 5번, 예전 `.3`·`.4`는 지움). USB에 이미 있는 같은 로그는 다시 복사하지 않고, 같은 로그의 짧은 사본은 새 사본으로 바꾼다. 2분이 안 되는 시동은 칸을 차지하지 않고 다음 시동이 같은 파일에 이어 쓴다(택시 v1.8.1과 같음).
- 설정 화면 버전 줄에 `_build by burrow`.
- PC 시험만 마침, 실차 확인 전.

## v1.5.4
- **단독 설치**: DME 명령 프로그램 2개(`mhd-maps-qnx`, `exhaust-flap-worker-qnx`)를 iDriveDeck 원본 소스(MIT, `src/workers/UPSTREAM.md`)로 직접 빌드해 `MhdMaps/`에 넣는다. iDriveDeck이 없는 차에서도 동작하고, iDriveDeck이 있는 차에서도 그대로 쓸 수 있다(같은 진단 통신 순서 규칙).
  - `gateway-ip.txt`가 없으면 게이트웨이를 자동으로 찾는다. 있으면 업데이트 때 그대로 옮긴다.
  - SSH로 처음 설치할 때는 두 프로그램에 `chmod 755`가 필요하다(README_ko.txt).
- **넓은 화면**: 택시 미터기가 실차에서 쓰는 영역(가로 16~1243, 세로 11~465)까지 사용. 맵 타일 292×226(글자 15% 크게), 밸브·쿨링 타일 604×92, 헤더는 크기 그대로 가운데. 이미지는 `tools/widen_tiles.py`로 v1.5.3 타일을 늘려 만들었다.
- **백업 정리**: USB 업데이트에 성공하면 `PluginBackups/`에 방금 교체한 직전 버전 하나만 남기고 오래된 `MhdMaps-…` 폴더를 지운다(택시 v1.7.3과 같음). 다른 앱의 백업은 건드리지 않는다.
- 배포 구조: 공통 구조(`MhdMaps/` + `SHA256SUMS` + `README_ko.txt`)만. `MhdMaps_update/` 복사본은 뺐다. 차에 v1.5.2 이하가 있으면 압축 푼 폴더 이름을 `MhdMaps_update`로 바꿔 USB 맨 위에 넣는다.
- 설정 화면 문구: USB에 업데이트가 없을 때 `No MHD update on USB`

## v1.5.3 수정
- USB 업데이트 폴더를 택시미터 v1.7.2와 같은 방식으로 찾음: `SHA256SUMS`와 `MhdMaps/VERSION`이 함께 있는 폴더를 USB 맨 위부터 두 단계 아래까지 찾고, 여러 개면 가장 높은 버전. 폴더 이름은 상관없다.
  - 옛 `MhdMaps_update/`와 `MhdMaps_update/MhdMaps_update/`도 그대로 찾아진다.
- 배포 zip 2개 (`make_packages.py`):
  - `mhd-suite-refine-v1.5.3.zip` 개인용 — 원본 로고, 옛 구조(`MhdMaps/` + `MhdMaps_update/`). 차에 있는 v1.5.2가 USB로 받을 수 있게 이번만 옛 구조를 유지.
  - `mhd-suite-refine-v1.5.3-공개용.zip` 공개용 — 로고 교체, 새 구조(`MhdMaps/` + `SHA256SUMS` + `README_ko.txt`). 압축 푼 폴더를 그대로 USB에.
- 화면·기능은 v1.5.2와 같다.

## v1.5.2 수정
- 설정 화면 아래를 상태 / 안내 / 버전 3줄로 (한 줄 36자 이내: 실차에서 긴 문구가 잘림)
  - 예: `Installed v1.5.2` / `Park, hold volume knob to restart`, `Logs copied: 6 files` / `USB: MHD Suite Refine Log`

## v1.5.1 수정 (에뮬 확인 결과)
- 상태 문구를 영어로 (헤드유닛은 실행 중 보내는 한글을 못 읽음: 택시미터 v1.6.0과 같은 문제)
- 부팅 팝업 삭제 → 저장된 맵을 못 읽었을 때만, MHD+ Suite 화면을 처음 열 때 맨 아래에 한 줄 알림 6초
  (한글 알림은 이미지 56401로 그려서 깨지지 않음)
- 로그를 USB 맨 위 "MHD Suite Refine Log" 폴더 안에 저장

## v1.5 추가: OPTIONS > MHD+ SUITE SETTING
- 로그를 USB에 복사: 최근 3번 시동분 (v1.5.5부터; USB의 logs/MHD Suite Refine Log 폴더에 mhd_MMDD_HHMM_now.log, prev1~2)
  - 기록 내용: 시작 버전, 저장된 맵, 맵/밸브/쿨링 요청과 DME 응답, 작업 프로그램 실행 실패, 업데이트 결과
- USB에서 업데이트 설치: USB 맨 위의 MhdMaps_update 폴더로 교체 (SSH 불필요)
  - 모든 파일 SHA-256 검사, ARM 파일·매니페스트(MhdMaps, 103) 확인 후에만 교체
  - 기존 폴더는 PluginBackups/MhdMaps-날짜시간 으로 보관, 실패하면 이전 버전으로 되돌림
  - 패키지에 없는 iDriveDeck 작업 프로그램 2개와 gateway-ip.txt는 설치된 것을 그대로 옮겨 씀
  - 완료 후 주차 상태에서 볼륨 노브를 길게 눌러 iDrive 재시작
- 맨 아래 버전 표시
- 저장된 맵 위치 변경: /var/opt/hmi/data/ID5/MhdMapsData/last-map.txt (업데이트로 플러그인 폴더가 바뀌어도 유지, v1.3 위치도 읽음)
- 로그·업데이트 코드는 택시미터 v1.4에서 실차 검증된 모듈을 가져옴

## 파일
- src/mhd_maps.cpp: 플러그인 코드 (원본: src/mhd_maps.orig.cpp)
- src/common/mhd_log.*, mhd_update.*: 로그와 USB 업데이트 (택시미터에서 가져옴)
- src/common, src/sdk: iDriveDeck 헤더 (MIT)
- src/workers + src/common의 diag_link·gauge_core·most/: iDriveDeck 워커 소스 그대로 (v1.5.4, `src/workers/UPSTREAM.md`)
- tools/widen_tiles.py: v1.5.4 넓은 화면 타일을 만든 도구
- plugin/: MhdMaps.xml, MhdMaps.manifest, MhdMaps_ALL_Images.zip, VERSION
- images/: 타일 원본 PNG
- tests/run.sh: 로그·업데이트 모듈 테스트
- build_refine_docker.sh: 빌드 스크립트

## 1. 빌드 (WSL, 택시미터와 같은 Docker 툴체인)
    cd source/mhd-suite-refine
    sh build_refine_docker.sh
- 프레임워크 파일 필요 없음 (택시미터와 같은 방식)
- 결과: deploy/ = MhdMaps/(처음 설치용, 워커 포함) + SHA256SUMS + README_ko.txt (그대로 USB 업데이트용)
- 마지막에 "ready: ... version 1.6.3"이 나오면 성공. "load check FAILED"가 나오면 설치하지 말고 출력을 확인

## 2. IDEmu 확인
- 시작 화면이 맵 1 진하게 / AUTO / OFF로 보이는지
- 타일 배치가 겹치지 않는지

## 3. 차량 설치 (WinSCP)
대상 폴더: /var/opt/hmi/data/ID5/Plugins/MhdMaps/

1) 백업 (SSH에서 한 줄)
    tar -cf /var/opt/hmi/data/ID5/MhdMaps_backup_YYYYMMDD.tar -C /var/opt/hmi/data/ID5/Plugins MhdMaps
   WinSCP로 이 tar 파일을 노트북에 복사해 둠
2) 폴더 안 파일 이름 확인 (.so 파일 이름이 libMhdMaps.so인지)
3) deploy/MhdMaps 안의 7개 파일 복사(덮어쓰기): libMhdMaps.so, mhd-maps-qnx, exhaust-flap-worker-qnx, MhdMaps.xml, MhdMaps.manifest, MhdMaps_ALL_Images.zip, VERSION
   (gateway-ip.txt가 있으면 그대로 둠). 이어서 `chmod 755 .../MhdMaps/mhd-maps-qnx .../MhdMaps/exhaust-flap-worker-qnx`
   이후 업데이트는 USB로: 압축 푼 배포 폴더를 그대로 USB에 → OPTIONS > MHD+ SUITE SETTING > USB에서 업데이트 설치
4) 주차 상태에서 iDrive 재시작 후 내 차량 메뉴 → MHD+ Suite 확인

## 되돌리기
    tar -xf /var/opt/hmi/data/ID5/MhdMaps_backup_YYYYMMDD.tar -C /var/opt/hmi/data/ID5/Plugins
iDrive 재시작. 원본 설치기로 MHD+ Suite를 다시 설치해도 원본으로 돌아감.

## 주의
- 휴대폰으로 플래싱한 뒤에는 이 앱에서 원하는 맵을 한 번 눌러 저장 파일을 맞출 것
- 휴대폰 MHD 앱 등 다른 곳에서 맵을 바꾸면 화면 표시와 다를 수 있음 (이 앱에서 맵을 한 번 누르면 다시 맞춰짐)

## 실차 확인 순서
1) 맵 2 → 타일 이동 확인 → 맵 1로 복귀
2) 시동 걸고 맥스쿨링 ON → 파랑 → 다시 OFF
3) 시동 끈 상태에서 맥스쿨링 ON → 거부되어 OFF 유지되는지
4) 밸브 AUTO → ON → OFF → AUTO (밸브가 없으니 타일 변화만 확인)
5) 맵 3 선택 → iDrive 재시작 → 맵 3이 그대로 표시되는지
6) SSH로 /var/opt/hmi/data/ID5/MhdMapsData/last-map.txt 삭제 → iDrive 재시작 → 화면 열 때 맨 아래 알림, 시동 후 맵 1로 전환되는지
7) OPTIONS > MHD+ SUITE SETTING: 맨 아래 버전(v1.5.1) 표시, 로그를 USB에 복사 → USB의 logs/MHD Suite Refine Log 폴더에 mhd_*.log 생기는지, 상태 문구가 영어로 깨지지 않는지
