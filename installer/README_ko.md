# NBTevo Apps Installer (Windows)

이 저장소의 앱을 Windows PC에서 헤드유닛에 설치·업데이트·롤백·제거하고, 헤드유닛을 재시작하는 프로그램입니다.
exe 파일 하나라 설치 과정 없이 실행하면 됩니다. 화면은 브라우저에 열립니다(`http://127.0.0.1:…`, PC 안에서만 열림).

## 쓰는 법
1. ENET 케이블로 PC와 차를 연결하고 시동(점화)을 켭니다.
2. Bavarian SSH 도구로 헤드유닛 SSH를 엽니다. (인스톨러는 SSH를 열지 않습니다.)
3. [Releases](../../../releases)에서 `NBTevo-Installer.exe`를 받아 실행합니다.
   - 처음 실행하면 Windows가 "PC 보호" 창을 띄울 수 있습니다: **추가 정보 → 실행**.
4. **① 연결**: 주소는 기본값(169.254.199.99) 그대로 두고 [연결].
   - 루트 비밀번호는 기본값(`ts&SK412`)을 자동으로 넣습니다. 맞지 않으면 입력칸이 나오고, 거기 입력한 비밀번호는 이 PC의 이 Windows 사용자만 풀 수 있게 암호화해 저장해 다음부터 자동으로 씁니다.
   - SSH가 hu-jacinto에 접속되면 앱이 있는 hu-omap으로 명령을 넘겨 보냅니다(`on -f hu-omap`). hu-omap에 바로 접속되면 그대로 씁니다.
5. **② 앱**: 앱마다 헤드유닛에 설치된 버전과 릴리즈 목록이 보입니다. 최신 버전이 기본으로 선택되고, 목록에서 이전 버전을 고르면 롤백입니다.
   - [설치/업데이트/롤백]: 내려받기 → zip 검사(SHA-256, ARM 실행 파일, manifest) → 임시 폴더에 올리고 한 번 더 읽어 비교 → 교체 → 이전 폴더 정리(아래 "이전 앱 백업"). 교체 중간에 실패하면 원래대로 되돌립니다.
   - [제거]: 앱 폴더를 USB에 백업한 뒤 지우고, USB가 없으면 완전히 삭제합니다.
   - **이전 앱 백업** (v1.4.1부터): 헤드유닛에 USB가 꽂혀 있으면 이전 앱을 USB의 `hu-app-backup/<플러그인>-<날짜시간>`에 복사하고, 파일을 하나씩 비교한 뒤에만 헤드유닛에서 지웁니다. USB가 없으면 백업 없이 삭제하고, 누르기 전 확인 창에 그렇게 나옵니다. USB 복사에 실패하면 지우지 않고 헤드유닛 `PluginBackups`에 남깁니다.
   - 인터넷이 안 될 때는 [zip 파일로 설치…]로 미리 받아 둔 릴리즈 zip을 고릅니다. 한 번 내려받은 zip과 목록은 PC에 남아 오프라인에서도 보입니다.
   - [PC에 저장]: 고른 버전을 검사한 뒤 `다운로드\NBTevo Apps\<앱>-v<버전>\`에 압축을 풀어 저장하고 폴더를 엽니다. 이 폴더가 그대로 USB 업데이트용입니다.
   - [USB에 저장]: 위쪽 USB 목록에서 고른 USB에 같은 폴더를 바로 씁니다(쓴 뒤 다시 읽어 비교). USB를 안전하게 제거하고 차에 꽂은 뒤 앱의 OPTIONS > 설정 > USB에서 업데이트 설치. 차는 FAT32·exFAT만 읽습니다.
   - 저장은 헤드유닛 연결 없이도 됩니다.
6. **③ 재시작**: 주차 상태에서 [헤드유닛 재시작]. 헤드유닛의 `OnOffDSICommander appreset`(볼륨 노브 길게 누르기와 같은 재시작)을 쓰고, 정말 꺼지는지 확인합니다. 20초 뒤에도 켜져 있으면 함께 들어 있는 `libcpreboot.so`(CPA Refine의 것, `source/cpa-refine/LICENSE`)로 한 번 더 재시작합니다(v1.4.2부터). 재시작하면 SSH가 닫힙니다.

## 버전 목록
목록의 각 줄 끝에 어디서 온 것인지 표시됩니다.

| 표시 | 출처 |
|---|---|
| `공개 릴리즈` | 이 저장소의 Releases |
| `공개 레포` | 이 저장소 `releases/<앱>/` 폴더의 zip |
| `개발 저장소` | 개발 저장소 `releases/` 폴더의 zip (확인을 마친 것) |
| `빌드 <커밋> · 미검증` | 개발 저장소 GitHub Actions 빌드 결과 (90일 뒤 GitHub에서 지워짐) |

- **같은 파일이 여러 곳에 있으면 한 줄만 보입니다.** 버전과 파일 크기로 같은 것인지 판단하고, 가장 공개된 쪽(공개 릴리즈 > 공개 레포 > 개발 저장소)을 남깁니다. GitHub는 릴리즈 자산 이름에서 한글을 빼기 때문에 이름으로 맞추지 않습니다.
- **한 버전에 배포본이 둘일 때**는 파일 이름 뒤의 `-<표시>`를 함께 보여 줍니다(예: `v1.5.3 · 공개 릴리즈 · 공개용`). 표시 없는 쪽이 위에 오고 기본으로 선택됩니다.
- **[빌드(미검증) 보기]** 를 켜면 Actions 빌드가 앱마다 최신 하나씩 나옵니다. 기본은 꺼져 있습니다.
- 목록은 PC에 24시간 저장해 다시 씁니다. GitHub가 로그인 없는 호출을 IP마다 시간당 60번으로 제한하기 때문입니다. **[새로고침]** 을 누르면 바로 다시 조회합니다.

## 개발 저장소 (비공개, 선택)
읽기 전용 GitHub 토큰을 넣으면 비공개 개발 저장소의 버전도 목록에 나옵니다. 토큰이 없으면 공개 릴리즈와 공개 레포만 보입니다.

토큰 만들기 (한 번만):
1. GitHub → 오른쪽 위 프로필 → **Settings** → 맨 아래 **Developer settings** → **Personal access tokens** → **Fine-grained tokens** → **Generate new token**
2. Token name: 아무거나 (예: `NBTevo installer`), Expiration: 원하는 기간 (최대 1년)
3. Repository access: **Only select repositories** → 개발 저장소 하나만
4. Permissions → Repository permissions: **Contents: Read-only**, **Actions: Read-only** (Metadata는 자동으로 Read-only)
5. **Generate token** → 나온 `github_pat_…`를 복사 (이 화면을 닫으면 다시 볼 수 없음)

인스톨러 위쪽 [종료] 왼쪽의 **[저장소 토큰]** 을 눌러 토큰을 붙여 넣고 [저장]. 저장소 칸은 비워 두면 토큰으로 찾아 채웁니다.
토큰은 `%APPDATA%\NBTevoInstaller\config.json`에 이 Windows 사용자만 풀 수 있게 암호화해 저장합니다. [토큰 지우기]로 지울 수 있고, GitHub에서 토큰을 지우면 바로 못 쓰게 됩니다.

PC에 남는 것: `%APPDATA%\NBTevoInstaller\` (저장한 비밀번호·토큰, 목록, 내려받은 zip). 지워도 됩니다.

## 앱마다 다른 점 (v1.1.0부터)
- **CPA Refine** (v1.2.0부터): [설치]로 설치합니다. 인스톨러가 배포 폴더를 헤드유닛의 `/fs/sda1/opt/cpa-own/CPA_Refine_v<버전>`에 올리고(SHA-256 검사, 올린 뒤 다시 읽어 비교) 앱의 설치 스크립트(`carplay-advanced.sh install --mode hud`)를 실행합니다. 차의 "USB에서 업데이트 설치"와 같은 방식이고, CPA가 아직 없는 차의 처음 설치도 됩니다. 스크립트가 시스템 파일을 바꾸기 전에 백업하고 실패하면 되돌립니다. 성공하면 이전 버전 사본을 지우고 부팅 루프 방지의 안전 모드를 풉니다. 끝나면 [헤드유닛 재시작]. [USB에 저장] → 차의 메뉴에서 설치하는 방법도 그대로 됩니다(CPA_own v1.7에서 처음 올릴 때만 USB 폴더 이름을 `CPA_own_v1.8`로). [제거]는 v1.4.1부터 됩니다(아래). v1.1.x 인스톨러에서는 예전처럼 USB 전용으로 보입니다.
- **CPA Refine 제거** (v1.4.1부터): [제거] 탭에서 앱의 제거 스크립트(`carplay-advanced.sh uninstall`)를 헤드유닛에서 실행합니다. `/bin/start_screen.sh`에서 CPA 줄만 지우고, 링크와 앱 폴더를 정리하고, 중간에 실패하면 원래대로 되돌립니다. 끝나면 남은 것이 없는지 확인합니다. 설정도 함께 지우며, **설정 남기기**를 켜면 남깁니다. 지운 앱·설정의 사본과 원본 파일 백업은 헤드유닛 `/var/opt/carplay-advanced-backups`에 있습니다(사본은 다시 설치하면 정리됨, `originals/`는 지우지 마세요). 스크립트는 헤드유닛에 있는 설치된 버전의 것을 SHA-256으로 확인해 쓰고, 없으면 릴리즈에서 받습니다.
- **백업된 앱** (v1.4.1부터): [제거] 탭 아래에 헤드유닛에 꽂은 USB와 헤드유닛 `PluginBackups`의 앱 폴더가 모두 나옵니다(앱 목록에 없는 앱 포함). 하나씩 **[되살리기]**(같은 앱이 설치돼 있으면 지금 것은 위 "이전 앱 백업"과 같이 처리) 하거나 **[삭제]** 할 수 있고, 설치된 앱은 **[헤드유닛에 최신 1개만 남기기]**, 제거된 앱은 **[헤드유닛에서 모두 삭제]** 로 정리합니다(USB의 백업은 그대로). 인스톨러로 다시 설치할 수 없는 앱(BoostDeck 등)은 하나씩만 삭제합니다. CPA Refine은 백업을 `/fs/sda1/opt/carplay-advanced-backups`에 따로 관리해서 이 목록에 없습니다. 이 폴더의 `originals`에는 순정 시스템 파일이 있고 CPA Refine을 삭제하거나 다시 설치할 때 쓰므로 직접 지우지 마세요.
- **DDU 덱**: `ID6LibraryLab`과 `ID6FullShiftDeck` 두 폴더를 함께 설치·제거합니다. BoostDeck·ShiftDeck이 있으면 설치할 때 정리할지 묻고, DDU를 제거할 때 보관한 두 앱을 되살릴지 묻습니다.
- **화면**: ② 앱 관리가 [설치]·[다운로드]·[제거] 탭으로 나뉩니다. 마지막으로 연 탭을 기억합니다.
- **헤드유닛에 있는 다른 앱**: 연결하면 iDriveDeck의 BoostDeck·ShiftDeck·Engine Fault Codes와 순정 NbtAad가 설치돼 있을 때 목록 아래에 보입니다. 제거하면 USB에 백업하고 USB가 없으면 삭제합니다. 이 앱들은 인스톨러로 다시 설치할 수 없습니다. NbtAad는 순정 읽기 전용 영역이라 표시만 합니다.
- 지우면 다른 앱에 영향이 있는 앱(DDU, MHD+ Suite Refine)은 제거 전에 영향을 알려 주고 "그래도 삭제하시겠습니까?"를 묻습니다.

## 새 앱·새 버전이 생겼을 때 (인스톨러는 다시 만들지 않음)
- **새 버전**: Releases에 `<앱 id>-v<버전>` 태그로 zip을 올리면 다음 실행부터 최신으로 잡힙니다.
- **새 앱**: 저장소 맨 위 [`apps.json`](../apps.json)에 한 줄 추가하면 됩니다. 인스톨러가 실행할 때마다 GitHub에서 읽습니다.

```jsonc
{
  "id": "taxi-meter",                              // 앱 id
  "name": "택시 미터기 (TaxiMeter)",                 // 화면에 보이는 이름
  "tag_prefix": "taxi-meter-v",                    // 릴리즈 태그 = 이것 + 버전
  "plugins_dir": "/var/opt/hmi/data/ID5/Plugins",  // 헤드유닛(hu-omap)의 설치 위치
  "plugins": ["TaxiMeter"],                        // zip 맨 위의 폴더 = 설치되는 폴더 (여러 개 가능)
  "keep_extra": false,                             // true: 설치된 파일 중 zip에 없는 것(예: 다른 앱의 워커)을 새 폴더로 옮김
  "usb_root": false,                               // true: USB 맨 위에 바로 풀기 (예전 "<플러그인>_update/" 구조의 앱)
  "dev_only": false,                               // true: 개발 저장소 토큰이 있을 때만 목록에 보임
  "note": "My Vehicle 메뉴의 택시 미터기"
}
```
- v1.2.0 기능 `ssh_install`: `"carplay-advanced"`이면 SSH로 앱의 설치 스크립트를 실행해 설치합니다(명령은 인스톨러 안에 고정, apps.json에서 받지 않음). 예전 인스톨러가 잘못 설치하지 않도록 `usb_only: true`는 그대로 둡니다.
- v1.1.0 기능(`usb_only`, `usb_name`, `usb_hint`, `installed_dir`, `external`, `removable`, `warn`, `replaces`)을 쓰는 앱은 `apps` 대신 **`more_apps`**에 넣습니다. v1.0.0 인스톨러는 `more_apps`를 읽지 않아서, 그 앱들을 잘못 설치하지 않습니다.
- zip 안에는 `<플러그인>/`(manifest와 `VERSION` 포함)과 `SHA256SUMS`가 있어야 합니다. 이 저장소의 배포 구조 그대로입니다.
- 인스톨러 자신의 새 버전은 `installer-v<버전>` 태그로 올립니다(`NBTevo-Installer.exe`가 든 zip). 실행 중인 인스톨러보다 높으면 화면 위에 알림이 뜨고, v1.4.1부터는 **[지금 업데이트]** 로 바로 바꿉니다: 내려받아 GitHub에 기록된 SHA-256과 비교 → 실행 파일 교체 → 새 버전으로 다시 시작. 새 버전이 시작되지 않으면 이전 버전으로 되돌립니다. v1.3.0 이하는 알림만 뜨므로 한 번은 직접 받아야 합니다.

## 빌드
Go 1.23 이상. 필요한 라이브러리(golang.org/x/crypto, x/sys)는 `vendor/`에 들어 있어 인터넷 없이 빌드됩니다.
```sh
sh installer/build.sh        # → installer/out/NBTevo-Installer.exe
```
버전은 `main.go`의 `Version`입니다. 화면에는 그 뒤에 `_Test`가 붙고, 공개용은 `sh installer/build.sh release`로 만들어 `_build by burrow`가 붙습니다. 태그·파일 이름·버전 비교에는 숫자만 씁니다.
