# CPA Refine 소스 (v1.4.8)

CarPlay 길 안내, 곡 정보, 시프트 인디케이터를 순정 HUD에 보여 주는 CarPlayMenu 플러그인의 소스입니다.
**BMW G30 전용**(NBTEvo_ID5_2403, 이더넷 KOMBI, 순정 HUD)이고, 다른 차에서는 확인하지 않았습니다.
설치만 하려면 소스가 아니라 [Releases](../../../../releases)의 zip을 받으세요. 메뉴와 설치 설명은 [`README_ko.txt`](README_ko.txt)에 있습니다.

> 개발 저장소의 소스를 옮긴 공개 사본입니다. 빌드 결과(`plugin/*.so`), 개발 노트, 변경 기록은 넣지 않았습니다.

## 폴더
| 폴더 | 내용 |
|---|---|
| `src/` | 플러그인 소스 (메뉴 `cpm.cpp`, iPhone 길 안내 `rghook.c`, 계기판 전송 `rgkombi.cpp`·`kombi.h`, HUD 위젯 `widget*.h`) |
| `plugin/` | 메뉴 XML, 글자, 부팅·USB 스크립트. 빌드하면 `.so` 4개가 여기에 생김 |
| `tools/` | 메뉴, 글꼴 그림, 게이지 그림을 만드는 스크립트와 정렬 검사 |
| `tests/` | PC에서 돌리는 시험 |
| `carplay-advanced.sh` | 설치 스크립트 |

## 빌드 (Ubuntu)
QNX 툴체인과 BMW 파일은 필요 없습니다.
```sh
sudo apt install clang lld llvm zsh ksh zip python3-pytest python3-pil fonts-noto-cjk
zsh build.sh                     # → plugin/*.so
python3 tools/check_align.py     # 마지막 줄이 OK여야 함
sh package.sh                    # → deploy/CPA_Refine_v<버전>/ 와 zip
```
시험은 `python3 -m pytest -q tests/test_kombi.py`처럼 파일별로 돌립니다. `tests/test_installer.py` 등 원본에서 온 일부 시험은 macOS용이거나 이 수정판에서 뺀 기능의 것이라 실패할 수 있습니다.

## 라이선스와 출처
**PolyForm Noncommercial 1.0.0**: 비상업 용도만 되고 판매는 안 됩니다. 다시 배포할 때는 [`LICENSE`](LICENSE)와 [`NOTICE`](NOTICE)를 함께 넣어 주세요.
- 원본: st1ng nbtevo-carplay-advanced → PirouetteFlip CPA_own v2.0 (G 시리즈 부분 대구ll오사방)
- 계기판 통신과 HUD 그림 전송: NBT-AAD(nanaisu), G30-ID6/NEXTHUD
- 안심주행 안내음: PirouetteFlip bmw-evo-id6-carplay-no-destination-voice
- 나머지는 `NOTICE`에 있습니다.
