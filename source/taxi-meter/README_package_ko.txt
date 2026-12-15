택시 미터기 (TaxiMeter) - BMW NBT EVO (ID6) 헤드유닛용

이 폴더 구성
  TaxiMeter\     앱 파일 (헤드유닛 Plugins 폴더에 들어가는 폴더)
  SHA256SUMS     파일 검사용 목록
  README_ko.txt  이 안내문

[처음 설치 - Windows 인스톨러]
  공개 저장소(github.com/ssmaggiry/NBTevo-apps-refine) Releases의 NBTevo-Installer.exe로
  [연결] -> 택시 미터기 [설치] -> [헤드유닛 재시작] 하면 된다. 아래 SSH 방법도 그대로 쓸 수 있다.

[처음 설치 - SSH]
1. 헤드유닛 SSH를 연다 (예: Bavarian SSH 도구). HMI 쪽(hu-omap)에 접속해야 한다.
2. WinSCP 등으로 TaxiMeter 폴더를 통째로 /var/opt/hmi/data/ID5/Plugins/ 에 복사한다.
3. 실행 권한을 준다:  chmod 755 /var/opt/hmi/data/ID5/Plugins/TaxiMeter/shift-deck-qnx
4. 주차 상태에서 볼륨 노브를 길게 눌러 iDrive를 재시작한다.

[업데이트 - USB]
1. 이 폴더를 이름 그대로 USB(FAT32 또는 exFAT)에 복사한다.
   USB 맨 위에 압축을 바로 풀어도 된다. 다른 폴더 두 단계 아래까지는 찾는다.
2. 택시 화면 > OPTIONS > 설정 > "USB에서 업데이트 설치"를 누른다.
   USB에 여러 버전이 있으면 가장 높은 버전을 설치한다.
3. "Installed v..."가 뜨면 주차 상태에서 볼륨 노브를 길게 눌러 재시작한다.
   검사에 실패하면 아무것도 바뀌지 않는다. 이전 버전은 /var/opt/hmi/data/ID5/PluginBackups/ 에 남는다.

  * v1.7.1 이하에서 처음 이 방식으로 올릴 때만: 폴더 이름을 TaxiMeter_update 로 바꿔서 USB 맨 위에 넣는다.

[삭제 - 인스톨러 또는 SSH]
  인스톨러의 [제거]를 누르거나,
  /var/opt/hmi/data/ID5/Plugins/TaxiMeter 폴더를 지우거나 다른 곳으로 옮긴 뒤 iDrive를 재시작한다.
