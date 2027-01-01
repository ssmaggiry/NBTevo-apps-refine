# 택시 미터기 (TaxiMeter)

한국 택시 미터기처럼 요금·거리·시간을 보여 주는 BMW NBT EVO(ID6) 헤드유닛용 장난 앱입니다.

iDriveDeck 저장소 없이 이 폴더만으로 빌드·설치합니다.
화면·통신 공통 코드 일부는 iDriveDeck(MIT 라이선스)에서 그대로 가져왔습니다 → `LICENSE-iDriveDeck.txt`

## 빌드
- 기본: GitHub Actions(Taxi build)가 공개 QNX 6.5 툴체인(GCC 4.9)으로 빌드. 결과물은 Artifact 하나(`TaxiMeter/`, `SHA256SUMS`, `README_ko.txt`)
- PC에서 직접 (WSL2 + Docker, QNX·프레임워크 파일 불필요)
  1. (Ubuntu) `sudo apt install -y docker.io git unzip && sudo usermod -aG docker $USER` → Ubuntu 창 닫고 다시 열기
  2. `git clone https://github.com/luka-dev/qnx65-armv7-toolchain.git ~/qnx65 && cd ~/qnx65 && ./host-scripts/qnx-run.sh build 4.9` (처음 한 번, 30~60분)
  3. `sh native/build_taxi_docker.sh` → `deploy/`에 `TaxiMeter/` + `SHA256SUMS` + `README_ko.txt`, 로드 안전 검사
- (예전 방식) 정식 QNX SDP 6.5: `sh native/build_taxi.sh` — 헤드유닛 프레임워크 2개가 필요 (`native/frameworks/README.txt`)

## 배포와 설치
- 배포 폴더 = `TaxiMeter/` + `SHA256SUMS` + `README_ko.txt` (`README_package_ko.txt`가 이 안내문). 압축을 푼 폴더 하나로 처음 설치와 USB 업데이트를 모두 함 (v1.7.2부터)
- 처음 설치
  - Windows 인스톨러(`NBTevo-Installer.exe`, 공개 저장소 Releases): [연결] → 택시 미터기 [설치] → [헤드유닛 재시작]. 사용법은 공개 저장소의 `installer/README_ko.md`
  - 직접 할 때: SSH(WinSCP)로 `TaxiMeter/`를 `/var/opt/hmi/data/ID5/Plugins/`에 복사 → 주차 상태에서 볼륨 노브 길게 눌러 재시작
- USB 업데이트: 압축 푼 폴더를 이름 그대로 USB에 넣고 "USB에서 업데이트 설치" (아래 설정 항목 참고). 인스톨러의 [USB에 저장]으로 바로 USB에 풀어 넣을 수도 있음
- 삭제: 인스톨러의 [제거], 또는 SSH로 `Plugins/TaxiMeter` 폴더를 지우거나 옮긴 뒤 재시작
- 앱 패키지 안의 Windows 설치기·`uninstall.sh`는 v1.7.2에서 뺐음. 지금의 인스톨러는 저장소 공용 프로그램으로 따로 배포됨

## 운행과 요금 (v1.8.0)
- 운행 시작/중지: 중지하면 요금이 멈추고, 다시 시작하면 화면의 요금에서 이어 감 (v1.7.3까지는 시작할 때 4,800원부터 다시 셈)
- 리셋 후 시작 (운행 버튼 오른쪽, v1.9.0; 그 전에는 "요금 리셋"): 운행을 중지한 상태에서만 동작. 요금 4,800원, 거리·시간 0으로 하고 바로 운행 시작. 할인은 꺼지고, 지금 있는 시·군이 새 출발지. 운행 중에는 흐리게 보이고 눌러도 아무 일 없음(로그에만 남음)
- 요금 기억: 요금·거리·주행/저속 시간·다음 100원까지 진행·할증 버튼을 `/var/opt/hmi/data/ID5/TaxiMeter/ride`에 저장. 헤드유닛을 다시 켜면 그 값이 운행 중지 상태로 보이고, 운행 시작을 누르면 거기서 이어 감
  - 저장하는 때: 운행 중 차가 멈출 때(차속 0), 멈춰 있는 동안 대기 요금이 100원 오를 때마다, 버튼을 누를 때, 화면을 닫을 때. 달리는 중에는 쓰지 않음
  - 파일이 깨졌으면 무시하고 4,800원으로 시작 (로그 `WARN saved ride unreadable`)

## 할증과 할인 (v1.9.0)
- 버튼: 심야, 시외, 할인, sports+ (야간은 v1.9.0, 할인 자리는 v1.9.1)
- 심야·시외·sports+는 항상 자동(v1.9.1, 설정의 체크박스를 뺌; 예전 설정 파일 `sport_link`, `surcharge_auto_off`는 읽지 않음)
- 심야: KST 22~04시에 자동. 비율은 서울시 요금표대로 22~23시·02~04시 20 %, 23~02시 40 %(`taxi_late_pct`). 낮에 직접 누르면 40 %
- 시외: 운행을 시작한 시·군(광역시는 하나)을 벗어나고 10초 뒤 켜짐, 돌아오면 꺼짐. 광명·위례·인천공항 같은 예외는 없음(주인 "복잡한 로직은 넣지 마"). 위치가 없으면 마지막 상태 그대로
- 자동으로 바꾸는 것은 시간대나 도시가 바뀔 때 한 번뿐이라 버튼으로 바꾼 것은 그때까지 유지(`taxi_auto_step`)
- 위치는 CDS `navigation.GPSPosition`. **좌표와 도시는 로그에 쓰지 않음**
- 지도 `native/src/common/taxi_city.bin`(약 200 m 격자, 252 KB)은 `tools/make_city.py`로 만들어 커밋하고 `.so` 안에 넣음: v1.8.7까지의 USB 업데이트는 모르는 파일이 있는 패키지를 거부함
- 할인(v1.9.1, v1.9.0의 이름은 특별할인): 운행을 중지한 뒤 정산할 때만 눌림. 화면 요금만 50 %, 1,000원 아래 버림(`taxi_shown_fare`), 다시 누르면 원래 요금. 운행 시작을 누르면 할인이 풀리고 원래 요금에서 이어 가고, 리셋 후 시작은 4,800원부터. 운행 중에는 흐리게 보이고 눌러도 아무 일 없음(로그에만 남음)

## 차에서 쓰는 설정 (택시 화면 > OPTIONS > TAXI METER SETTING)
- 드라이브 모드 연동 (v1.7.0, v1.9.1부터 설정 줄 없이 항상): 순정 화면 프로그램이 CDS로 알려 주는 주행모드(`driving.mode35up`, v1.8.5부터; 그 전에는 MOST CF0, 번호는 같음)를 받아, SPORT 계열(스포츠·스포츠 플러스·스포츠 인디비주얼)이면 sports+ 할증을 켜고 COMFORT·ECO 계열이면 끔. ADAPTIVE와 처음 보는 값은 할증을 끄고, 처음 보는 값은 로그에 `WARN`으로 남김. 신호가 없을 때는 버튼으로 동작
  - 연동 중 sports+ 버튼 = **마크 전용** (할증은 안 바뀜). 누를 때마다 버튼 그림이 0.3초 반대로 깜빡임(글자 표시 없음). 1.5초 안에 연달아 누른 건 한 묶음으로 세어 `MARK #번호 x횟수 mode=이름 (값)`를 `taxi.log`에 남김. 약속: 기본 모드 1번, 플러스 2번, 인디비주얼 3번
- 줄 순서(v1.9.1, 주인 결정): 로그를 USB에 복사, USB에서 업데이트 설치, 결과 줄, 빈 줄, 유상 운송 금지 안내, 버전. 여섯 줄이라 버전이 첫 화면에 보임
- 결과 줄 (v1.8.1): 평소엔 비어 있고, 로그 복사·업데이트 결과만 약 10초 보임 (설치 성공은 재시작할 때까지). 드라이브 모드 표시(`Drive mode: …`)와 안내 줄은 뺌
- 유상 운송 금지 안내 ▶ (v1.8.1): 누르면 여객자동차 운수사업법 제90조 안내 화면 (그림 한 장, `tools/wide_layout.py`의 `notice_page`)
- 설정 화면 맨 아래 줄: `TaxiMeter v<버전>_build by burrow` (시험판은 `_Test`까지만)
- ☐ 로그를 USB에 복사: 최근 3번 시동분(`/var/opt/hmi/data/ID5/TaxiMeter/logs/taxi.log`, `.1`, `.2`; v1.8.0까지는 5번) → USB의 `logs/Taxi Meter Log/` 폴더에(v1.8.4까지는 USB 맨 위 `Taxi Meter Log/`) `taxi_MMDD_HHMM_now.log`, `_prev1~2.log`
  - v1.8.1: USB에 이미 있는 같은 로그는 다시 복사하지 않음. 2분이 안 되는 짧은 시동은 칸을 차지하지 않고 다음 시동이 같은 파일에 이어 씀
- ☐ USB에서 업데이트 설치 (v1.7.2): USB 맨 위나 두 단계 아래까지의 폴더 중 `SHA256SUMS`와 `TaxiMeter/VERSION`이 있는 폴더를 찾음(폴더 이름은 상관없음, 예전 `TaxiMeter_update`도 됨, 여러 개면 가장 높은 버전). 검사(SHA-256, ARM, manifest) → 복사 → 교체. 실패 시 변경 없음/자동 복구, 이전 버전은 `PluginBackups`. 완료 후 볼륨 노브로 재시작
  - v1.7.1 이하에서 v1.7.2로 올릴 때만: 폴더 이름을 `TaxiMeter_update`로 바꿔 USB 맨 위에 넣어야 함
- 버전: `native/VERSION` (설정 화면 맨 아래에 표시). 업데이트를 만들 때마다 올리세요

## 버전 규칙
- 버전 규칙은 저장소 맨 위 `CLAUDE.md`의 공통 규칙을 따른다 (맨 뒤 = 수정·보완, 가운데 = 새 기능, 맨 앞 = 완전히 새로).
- v1.4.1: 넓은 화면 배치(글자 21 px, 로고 가운데, 여백) · v1.5.0: 대기 상태로 시작, RPM으로 시동 확인, 이상한 차속 무시, 로그에 차속·RPM 기록
- v1.6.0: 설정 화면 아래 상태 메시지를 영어로 (실차 HMI는 실행 중 보내는 글자를 Latin-1로 읽어 한글이 깨짐), 실차연동 체크 시 메시지 없음
- v1.6.1: 속도 워커 1초 반복 실행 수정 (실차 HMI는 waitpid에 ECHILD를 줌 → 프로세스 확인 + 15초 무응답 규칙), 모드 탐색 개선(1초에 최대 5개, 진행 상황 저장·이어서, 설정 화면에 `Mode scan NN%`), sports+ 버튼 탭 시 로그에 `MARK`, `mode.txt` 지원
- v1.6.2: DME 탐색(D000-DFFF)이 실차에서 하나도 대답하지 않아 끄고, 아이드라이브가 MOST로 받는 신호를 읽기 전용으로 기록 (Vehicle 05.00: 228 GearBox, 22C, CC2 GearIndicator, CEC~CF0 FES 드라이브 모드 / C0.05: D09 GearboxProgramDisplay — IDEmu `hmi_most_map.json` 기준), 설정 화면에 `Signal watch: …` 표시, 빈 탐색 바퀴 반복 수정, 로그를 USB의 `Taxi Meter Log` 폴더에 복사
- v1.7.0: 드라이브 모드 연동 완성(MOST CF0 → 할증, 체크박스 이름 "드라이브 모드 연동"), 연동 중 sports+ 버튼은 마크 전용(횟수 묶음, 버튼 깜빡임, 신호 값 기록), 쓸모없던 DME 탐색 코드 제거, 로그 시각을 한국시간으로, 설정 화면 아래를 상태 / 안내 / 버전 3줄로 (한 줄 36자 이내)
- v1.7.1: CF0 07·08 바로잡음(07 ECO PRO, 08 ECO), 처음 보는 모드 값은 ADAPTIVE로(할증 끔, 값은 로그에), 설정 화면 상태 줄을 `Drive mode: …`로(할증 표시 삭제), 시동 끈 뒤 DME가 주는 255 km/h를 정상 정차로 처리(ERROR 안 남김), 끊김 없이 반복되던 `speed link up` 줄 제거, 로그 줄에 CF0 값 표시
- v1.8.0: 요금 기억(헤드유닛을 꺼도 정지 전 요금·거리·시간을 저장, 운행 시작 시 이어 감), 운행 버튼 옆 요금 리셋 버튼(운행 종료 상태에서만)
- v1.8.1: 설정 화면에 유상 운송 금지 안내, 드라이브 모드 표시 줄 삭제, 로그 3번 시동분만 보관(예전 `.3`·`.4`는 지움)·중복 복사 안 함·짧은 시동 이어 쓰기, RPM은 5초마다(차속이 이상하면 바로)
- v1.8.2: 지난번에 차속을 받은 경로(MOST 또는 게이트웨이)를 기억해 그 경로부터 연결(실차에서 앱을 열고 9~10초 걸리던 것), 운행 중에는 차속이 없어도 말이 정차 때처럼 천천히 움직임(요금·거리·시간은 멈춤), 앱을 열고 5초 안에 차속이 없으면 로그에 이유 기록
- v1.9.1 (2027-01-01, 테스트 중): "특별할인"을 "할인"으로, 운행 중지 상태에서만 눌림(정산), 버튼 순서 심야·시외·할인·sports+, 드라이브 모드 연동과 할증 자동은 설정 줄 없이 항상 켜짐
- v1.9.0 (2027-01-01): 심야·시외 자동, 야간 버튼 대신 특별할인, "리셋 후 시작", 설정에 할증 자동. 글자 그림을 색상표 PNG로 저장해 이미지 묶음이 약 935 KB로 줄어듦
- v1.8.7: 메뉴 미리보기 그림(유니콘)을 화면이 안 보이게 된 뒤 0.7초 지나 되돌림(다른 앱으로 넘어가는 중에 비치지 않게, DDU 1.0.5와 같은 방식). 설정·안내 화면에서 돌아오면 바로 미터기.
- v1.8.6: 차속과 RPM도 헤드유닛의 CDS(`driving.speedActual`, `engine.RPMSpeed`)로 받음. 12/28 출근 로그에서 DME 차속과 최대 3 km/h, 거리 2.6 % 차이(DME 값은 소수점을 버린 정수라 조금 낮음). 차속 워커, 진단 통로, MOST 코드, 포트 42890·42891을 모두 뺌. 메뉴 미리보기에 유니콘과 BMW M TAXI 로고 그림(`tools/make_cover.py`, 이미지 60580, 모델 112). 바탕이 투명한 그림이고, 화면이 열릴 때(포커스)까지 미터기 그림들은 비워 둠. 가운데는 실차 사진으로 잰 페이지 x 167, y 238. `wide_layout.py`를 다시 돌린 뒤에는 `make_cover.py`도 다시
- v1.8.5: 드라이브 모드를 MOST 대신 CDS로 받음. 1초마다 9개 값을 묻던 MOST 감시(드라이브 모드·기어·D/S/M)와 `probe.log`를 뺌(차속·RPM 진단 통로는 그대로), 로그를 USB의 `logs/Taxi Meter Log/`에 복사. CDS의 차속(`driving.speedActual`, `driving.speedDisplayed`)과 RPM(`engine.RPMSpeed`)을 지금 방식(DME)의 값과 나란히 로그에만 적음(`CDS compare:`, 달릴 때 15초마다와 1분 요약). 요금은 DME 차속 그대로. 차속 이름 두 개는 차에서 확인 전.
- v1.8.4: 초록 운행 버튼의 글자를 "주행 시작"에서 "운행 시작"으로 (빨간 버튼 "운행 중지"와 맞춤)
- v1.8.3: 빨간 운행 버튼의 글자를 "운행 종료"에서 "운행 중지"로(`tools/wide_layout.py`의 `ride_art`), 버튼 동작은 그대로. 드라이브 모드 연동이 켜져 있으면 저장된 sports+를 재시동 뒤에 이어 쓰지 않음(스포츠로 달린 다음 컴포트로 시동을 걸면 유니콘이 먼저 나왔다가 말로 바뀌던 것); 연동이 꺼져 있으면 전처럼 버튼 상태를 기억
- v1.7.3: USB 업데이트 성공 후 `PluginBackups`의 예전 `TaxiMeter-<시각>` 백업을 지우고 최신 1개(방금 교체한 이전 버전)만 남김(v1.7.2까지는 업데이트마다 하나씩 쌓였음). 다른 앱 백업은 건드리지 않음
- v1.7.2: ADAPTIVE를 CF0 `0A`로 고정(실차 마킹), 처음 보는 값은 OTHER(할증 끔, 로그 WARN), USB 업데이트가 폴더 이름 없이 패키지를 찾음(압축 푼 폴더를 그대로 USB에), Windows 설치기·`uninstall.sh`·`mode.txt` 읽기 제거

## 차속 받는 방식 (v1.8.6)
- 헤드유닛의 순정 화면 프로그램이 CDS로 알려 주는 차속과 RPM을 받기만 함. 차에 아무것도 묻지 않고, 따로 도는 프로그램도 없음
- 값은 바뀔 때만 옴. 정차 중이나 시동이 꺼졌을 때는 오래 안 와도 정상. 달리는데 차속도 RPM도 5초 동안 안 바뀌면(시동이 켜져 있으면 RPM은 1초에 10번쯤 바뀜) 끊긴 것으로 보고 요금 일시정지
- RPM 0(시동 꺼짐)이면 차속을 0으로 봄: 거리는 안 늘고 대기시간만 흐름. 250 km/h를 넘는 값은 무시하고 일시정지
- 로그: `speed: registered`, 처음 받은 값, `speed <km/h>, rpm <rpm>` 줄은 바뀔 때만(시동 켜짐/꺼짐, 10 km/h 이상 변화, 무시한 값), 끊기면 `speed link lost: <이유>`
- 앱을 열면 대기 상태(운행 중지)로 시작 → **운행 시작** 버튼으로 미터기 작동
- 패키지의 `shift-deck-qnx`는 아무 일도 안 하는 빈 프로그램(`native/src/workers/retired_worker.c`). v1.8.5 이하의 USB 업데이트가 이 파일이 없는 패키지를 거부해서 남겨 둠
- v1.8.5까지는 DME에 진단으로 물었음(OBD 0x0D, 0x0C, 게이트웨이 HSFZ 또는 MOST 터널). 그 코드는 git 기록(1.8.5_Test, `6df5df7`)에 있음

## 헤드유닛 화면 규칙 (IDEmu에서 측정, 빌드 도구가 자동으로 지킴)
- 이미지 묶음(`TaxiMeter_ALL_Images.zip`)은 1,024,000 바이트 이하 — 넘으면 이미지가 전부 안 나옴("resource file too large!"). 말 애니메이션은 256색 PNG로 저장
- 가로·세로가 둘 다 54 px 미만인 이미지는 HMI가 54 px까지 키움 → 작은 숫자는 위쪽에 투명 여백을 붙여 높이 54 px로 배치
- 한 화면(state)에 요소는 60개까지 (지금 53개)

## 다른 앱과 함께 쓸 때
- v1.8.6부터 진단 통로와 포트를 쓰지 않아 DDU·MHD 등과 겹치지 않음
- 커넥터 150 · 이미지 60000~60900은 iDriveDeck 13개 앱, CarPlay Advanced(커넥터 201, 이미지 없음)와 겹치지 않음

## 드라이브 모드·기어 신호 (v1.7.0)
- 값과 근거는 저장소 `docs/MOST_signals.md`. CF0 첫 바이트: 01 SPORT, 02 SPORT+, 03 SPORT INDIVIDUAL, 04 COMFORT, 05 COMFORT+, 07 ECO PRO, 08 ECO, 09 ECO INDIVIDUAL, 0A ADAPTIVE (v1.7.2), 그 밖의 값과 00·FF는 OTHER (둘째 바이트 01 = 바뀌는 중, 00 = 확정). v1.8.5부터는 CDS `driving.mode35up`의 `{"mode":n}`으로 같은 번호를 받음(0은 값 없음, 이때는 버튼이 정함)
- 기어: 228 (P 03, R 02, N 01, D 05, 00 정보 없음) + D09 (D 00, S 01, M 02). v1.8.5부터 택시는 읽지 않음(HUD Advanced가 D09를 읽음)
- 예전 방식(DME 0x22 탐색, `probe.txt`, 워커의 `mode.txt` 읽기)은 실차에서 응답이 없어 v1.7.0에서 뺐음. USB 업데이트의 `mode.txt` 받기도 v1.7.2에서 뺌

## QNX 없이 할 수 있는 확인
- `make -C native test` : 요금 계산·드라이빙 모드 판정·로그 순환·USB 복사·USB 업데이트(체크섬 불일치, 파일 누락, 교체 실패 복구 포함) 테스트, 플러그인 전체를 가짜 프레임워크로 돌려 CDS 차속·RPM·드라이브 모드 확인(`tests/test_taxi_cds.cpp`), XML/이미지/ID 일관성, 플러그인 문법 검사(대상 플래그)
- `make -C native layout AREA="W H X Y"` : 화면 영역을 바꿔 XML·이미지·미리보기 재생성
- `make -C native preview` : 설치되는 XML·이미지 + C 코어(WebAssembly)로 `preview/TaxiMeter_preview.html` 재생성 (clang 필요)

## 구성
- `native/` 소스·빌드 스크립트 (`src/plugins/taxi_deck.cpp`, `src/common/taxi_meter.c` 가 택시 앱 본체)
- `native/reference/` 다른 앱 manifest (ID 충돌 검사용, 빌드에는 안 쓰임)
- `tools/build_taxi_layout.py` 레이아웃 생성기 · `art/` 원본 이미지 · `preview/` 미리보기 · `README_package_ko.txt` 배포 폴더 안내문

## 메모
- 속도 워커는 iDriveDeck의 ShiftDeck 워커와 같은 프로그램이지만, 이 패키지에서 직접 빌드해 TaxiMeter 폴더 안에서 따로 실행됨 (ID·포트는 위 "다른 앱과 함께 쓸 때" 참고)
