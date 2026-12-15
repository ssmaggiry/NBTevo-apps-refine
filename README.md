# NBTevo Apps Refine

BMW NBT EVO (iDrive 6, ID6) 헤드유닛용 커스텀 앱 모음입니다.
대상: NBT EVO, QNX 6.5 ARMv7, 화면 1440 × 540 (BMW G30 540i, 펌웨어 Y24073J에서 확인)

| 앱 | 폴더 | 최신 버전 |
|---|---|---|
| 택시 미터기 (TaxiMeter) | [`source/taxi-meter/`](source/taxi-meter/) | [v1.7.2](../../releases/tag/taxi-meter-v1.7.2) |

## 설치는 Windows 인스톨러로
[Releases](../../releases)의 **`NBTevo-Installer.exe`** 하나로 앱 설치·업데이트·이전 버전으로 롤백·제거·헤드유닛 재시작, 원하는 버전을 PC·USB에 저장(USB 업데이트용)까지 할 수 있습니다.
ENET 케이블을 연결하고 Bavarian SSH로 SSH를 연 뒤 실행하세요. 루트 비밀번호는 자동으로 입력하고, 새로 릴리즈된 버전은 자동으로 목록에 나옵니다.
→ 사용법: [`installer/README_ko.md`](installer/README_ko.md)

아래의 SSH·USB 방법도 그대로 쓸 수 있습니다.

> ⚠️ 헤드유닛에 SSH 루트로 파일을 넣는 비공식 수정입니다. 문제가 생겨도 책임지지 않으며, 본인 차에서 본인 책임으로 사용하세요.

## 택시 미터기
한국 택시 미터기처럼 요금·거리·시간을 보여 주는 장난용 앱입니다. 차속은 진단 통로로 1초에 한 번 읽고, 드라이브 모드(SPORT 계열)에 따라 할증을 자동으로 켤 수 있습니다.

### 내려받기
[Releases](../../releases)에서 `taxi-meter-v<버전>.zip`을 받아 압축을 풉니다. 안에는 다음이 들어 있습니다.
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

## 크레딧
화면·통신 공통 코드 일부는 [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck)(MIT 라이선스)에서 가져왔습니다 → [`source/taxi-meter/LICENSE-iDriveDeck.txt`](source/taxi-meter/LICENSE-iDriveDeck.txt)
