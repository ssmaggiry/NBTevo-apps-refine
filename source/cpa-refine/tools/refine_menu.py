#!/usr/bin/env python3
"""CPA Refine 1.1.0 - 1.2.0: writes the HUD-only menu (plugin/CarPlayMenu-hud.xml), the one the car runs (a G series with the Ethernet
KOMBI, HUD-only install). Run by build.sh. The rows' texts are Korean and written in the XML itself (as the TaxiMeter and MHD Refine
menus); the app's name and the pages' titles stay English. The status, hint and version lines are Richtext models the plugin sets
at run time (English: text sent at run time is read as Latin-1 by the HMI).

   20  CarPlay Advanced
         >  CarPlay 경로안내 설정           -> 731 (1.3.4_Test, button 730 / 732: the two route rows moved off the main page)
         >  HUD 위젯                        -> 711
         >  Update & Logs                   -> 621
            (two empty lines)               labels 644 / 645, model 634: the version is the page's sixth and last line (1.3.6_Test)
            CPA Refine v<version>           label 643, model 632 (1.4.8_Test; in 1.4.7_Test a button to 791)
  731  HUD ROUTE (1.3.4_Test)
         [x] CarPlay 경로안내                action 8 / model 19      hud_guidance (1.4.5_Test; "HUD 길 안내" before)
         [x] 도로명에 곡목 표시              action 242 / model 243   hud_song_off (present = off; was "곡목 표시")
         [x] 스포츠 모드 시 인디케이터        action 780 / model 781  hud_route_sport_off (1.4.5_Test): the RPM screen in Sport over a route
  (1.1.1: the two song tests, 601 SONG (NO ROUTE) and 611 SCROLL SPEED, are out; 1.1.2 - 1.1.3's 거리 막대 시험 (660 / 661) out in
   1.1.4: the KOMBI drew no bar for a CarPlay route)
  621  CPA REFINE SETTING
         [ ] CarPlay logs 수집              action 147 / model 148  debug_log
         [ ] logs를 USB로 복사              action 151 / model 152
         [ ] USB에서 업데이트 설치           action 155 / model 156  (the head unit restarts after a good install)
            status, hint                    labels 670 / 671, models 630 / 631
         >  CPA Refine v<version>           -> 791 (button 790 / 672; the owner, 2026-12-26: here instead of on page 20, 1.4.8_Test)
  711  HUD WIDGET (1.3.2_Test, button 710 / 712 on page 20)
         the everyday (D, S) screen, one of three (1.4.1_Test, the owner 2026-12-22; checkboxes as everywhere):
         [ ] OFF                            action 690 / model 691  no hud_widget
         [x] 곡 정보                        action 694 / model 695  hud_widget (the default of a new install)
         [ ] 시프트 인디케이터                     action 772 / model 773  hud_widget + hud_widget_rpm
         [x] 스포츠 모드 시 인디케이터        action 774 / model 775  hud_sport_rpm_off (present = off): the RPM screen in Sport without a
                                            route, with OFF too (1.4.5_Test; on page 741 before)
         >  Red Zone Setting                -> 741 (button 740 / 742; "시프트 라이트 설정" before 1.4.5_Test)
         (out: HUD 위젯 켜기, HUD에 곡 정보 표시, 704 / 705 / 706; 698 / 699 / 702 / 703 since 1.3.3_Test: ids unused)
  741  RED ZONE (SHIFT LIGHT until 1.4.4_Test; 1.4.0_Test: red zone in steps of 500, diesel cars too; 1.4.1_Test: no 끄기, 743 / 752 / 761 unused)
         [ ] 4500 rpm .. 7000 rpm           actions 744 .. 749 / models 753 .. 758 (the red zone, 6500 without a choice; writes
                                            hud_shift_rpm "<first> <blink> <red>": 1/2 and 85 % of the red zone)
            Red 6500 Blink 5525 Lights 3250 label 770, model 771
  791  VERSION (1.4.7_Test, the owner 2026-12-26: hidden behind the version row, on page 621 since 1.4.8_Test)
         >  안전 모드 해제                  -> 801 (button 800 / 802)
         >  이전 버전으로 되돌리기          -> 811 (button 810 / 812): only when VERSION ends in _Test; a release leaves out this one
                                            row, everything else (the page, its ids, the code) is the same
  811  PREVIOUS VERSION (1.4.7_Test): the release folder of the version before (carplay-advanced.sh keep_previous) installed again
            다시 설치한 뒤 재부팅합니다          label 817
            1.4.7_Test -> 1.4.6_Test            label 818, model 637
         [ ] 되돌리고 재부팅                action 814 / model 815  (src/cpm.cpp usb::onBack -> usb.sh back)
            status, hint                    labels 819 / 820, models 638 / 639
  801  SAFE MODE (1.4.7_Test): the warning first, then the row that leaves boot.sh's safe mode without an install from USB
            오류로 재부팅됐다면 반복될 수 있음   label 793 (written here: Korean sent at run time is read as Latin-1)
            먼저 로그를 USB에 복사하세요         label 794
         [ ] 해제하고 재부팅                action 196 / model 197  (src/cpm.cpp usb::onReboot; does nothing out of safe mode)
            status, hint                    labels 795 / 796, models 635 / 636
            Short boots in a row: 0 / 2     label 798, model 640 (1.4.7_Test, the owner 2026-12-26: the last line)
"""
import sys
from pathlib import Path
import xml.etree.ElementTree as ET
from xml.sax.saxutils import quoteattr

# the ids src/cpm.cpp uses (CPM_HUD_ONLY); tests/test_refine_menu.py checks that the two agree
# 1.1.1: the song tests are out (their ids 600..617 stay unused); 1.1.4: the bar test too (660 / 661 / 662 unused)
TEXT_STATUS, TEXT_HINT, TEXT_VERSION, TEXT_BLANK_MAIN = 630, 631, 632, 634  # 633: the version's label until 1.4.6, unused
# 1.4.0_Test: the shift light page (src/cpm.cpp kShift, kTextShift)
SHIFT_ACTIONS = tuple(range(744, 750))  # 750, 751, 759, 760, 768, 769: the first draft's 3500 / 4000, unused
SHIFT_MODELS = tuple(range(753, 759))
SHIFT_TEXTS = tuple('%d rpm' % r for r in range(4500, 7001, 500))
TEXT_SHIFT = 771
TEXT_SAFE, TEXT_SAFE_HINT = 635, 636  # 1.4.7_Test: the safe mode page
TEXT_BACK, TEXT_BACK_STATUS, TEXT_BACK_HINT = 637, 638, 639  # 1.4.7_Test: the previous version's page
TEXT_COUNT = 640  # 1.4.7_Test: the safe mode page's count of short boots
VERSION = (Path(__file__).resolve().parents[1] / 'VERSION').read_text().strip()


def build(version=VERSION):
    test = version.endswith('_Test')
    label = f'CPA Refine v{version}' + ('' if test else '_build by burrow')  # as build.sh's CPA_LABEL
    L = ['<?xml version="1.0" encoding="UTF-8"?>',
         '<!-- CPA Refine: the HUD-only menu, generated by tools/refine_menu.py (build.sh). Do not edit by hand. -->',
         '<pluginApps>',
         '  <pluginApp applicationType="Custom" insertStateID="20" insertAfterFocusID="8195" text="CarPlay Advanced" textModel="10">',
         '  <entryButton action="2" id="1" model="10" text="CarPlay Advanced" />',
         '  <actions>',
         '    <combinedAction id="2">', '      <actions>', '        <raAction id="3" />', '        <hmiAction id="4" target="20" />',
         '      </actions>', '    </combinedAction>']
    for a in (8, 242, 147, 151, 155, 690, 694, 772, 774, 780, 196, 814) + SHIFT_ACTIONS:
        L.append(f'    <raAction id="{a}" />')
    for a, target in ((620, 621), (710, 711), (730, 731), (740, 741), (790, 791), (800, 801), (810, 811)):
        L.append(f'    <hmiAction id="{a}" target="{target}" />')
    L += ['  </actions>', '  <models>', '    <textIdModel id="10" textId="1">', '      <synonyms />', '    </textIdModel>']
    for m in (19, 243, 148, 152, 156, 691, 695, 773, 775, 781, 197, 815) + SHIFT_MODELS:
        L.append(f'    <raBoolModel id="{m}" />')
    for m in (TEXT_STATUS, TEXT_HINT, TEXT_VERSION, TEXT_BLANK_MAIN, TEXT_SHIFT, TEXT_SAFE, TEXT_SAFE_HINT, TEXT_BACK, TEXT_BACK_STATUS, TEXT_BACK_HINT, TEXT_COUNT):
        L.append(f'    <raDataModel id="{m}" modelType="Richtext" />')
    L += ['  </models>', '  <events />', '  <hmiStates>',
          '    <hmiState id="20" text="CarPlay Advanced" textModel="10">', '      <components>',
          '        <button action="730" id="732" text="CarPlay 경로안내 설정" />',  # 1.3.4_Test
          '        <button action="710" id="712" text="HUD 위젯" />',  # 1.3.2_Test
          '        <button action="620" id="642" text="Update &amp; Logs" />',
          f'        <label id="644" model="{TEXT_BLANK_MAIN}" />',  # 3 rows + 2 + version = 6
          f'        <label id="645" model="{TEXT_BLANK_MAIN}" />',
          f'        <label id="643" model="{TEXT_VERSION}" />',  # 1.4.8_Test: a label again (1.4.7_Test: the button 790)
          '      </components>', '    </hmiState>']
    L += ['    <hmiState id="621" text="UPDATE &amp; LOGS">', '      <components>',
          '        <checkbox action="147" id="150" model="148" text="CarPlay logs 수집" />',
          '        <checkbox action="151" id="154" model="152" text="logs를 USB로 복사" />',
          '        <checkbox action="155" id="158" model="156" text="USB에서 업데이트 설치" />',
          f'        <label id="670" model="{TEXT_STATUS}" />',
          f'        <label id="671" model="{TEXT_HINT}" />',
          f'        <button action="790" id="672" text={quoteattr(label)} />',  # 1.4.8_Test: the way to 791, from page 20
          '      </components>', '    </hmiState>']
    L += ['    <hmiState id="731" text="HUD ROUTE">', '      <components>',  # 1.3.4_Test
          '        <checkbox action="8" id="24" model="19" text="CarPlay 경로안내" />',
          '        <checkbox action="242" id="245" model="243" text="도로명에 곡목 표시" />',
          '        <checkbox action="780" id="782" model="781" text="스포츠 모드 시 인디케이터" />',  # 1.4.5_Test
          '      </components>', '    </hmiState>']
    L += ['    <hmiState id="711" text="HUD WIDGET">', '      <components>',  # 1.3.2_Test
          '        <checkbox action="690" id="692" model="691" text="OFF" />',  # 1.4.1_Test: one of three
          '        <checkbox action="694" id="696" model="695" text="곡 정보" />',
          '        <checkbox action="772" id="776" model="773" text="시프트 인디케이터" />',
          '        <checkbox action="774" id="777" model="775" text="스포츠 모드 시 인디케이터" />',  # 1.4.1_Test; here since 1.4.5_Test
          '        <button action="740" id="742" text="Red Zone Setting" />',  # 1.4.0_Test (the checkbox 704 before)
          '      </components>', '    </hmiState>']
    L += ['    <hmiState id="791" text="VERSION">', '      <components>',  # 1.4.7_Test
          '        <button action="800" id="802" text="안전 모드 해제" />']
    if test:
        L.append('        <button action="810" id="812" text="이전 버전으로 되돌리기" />')
    L += ['      </components>', '    </hmiState>',
          '    <hmiState id="811" text="PREVIOUS VERSION">', '      <components>',  # 1.4.7_Test
          '        <label id="817" text="다시 설치한 뒤 재부팅합니다" />',
          f'        <label id="818" model="{TEXT_BACK}" />',
          '        <checkbox action="814" id="816" model="815" text="되돌리고 재부팅" />',
          f'        <label id="819" model="{TEXT_BACK_STATUS}" />',
          f'        <label id="820" model="{TEXT_BACK_HINT}" />',
          '      </components>', '    </hmiState>',
          '    <hmiState id="801" text="SAFE MODE">', '      <components>',  # 1.4.7_Test
          '        <label id="793" text="오류로 재부팅됐다면 반복될 수 있음" />',
          '        <label id="794" text="먼저 로그를 USB에 복사하세요" />',
          '        <checkbox action="196" id="797" model="197" text="해제하고 재부팅" />',
          f'        <label id="795" model="{TEXT_SAFE}" />',
          f'        <label id="796" model="{TEXT_SAFE_HINT}" />',
          f'        <label id="798" model="{TEXT_COUNT}" />',  # 1.4.7_Test: the sixth and last line
          '      </components>', '    </hmiState>']
    L += ['    <hmiState id="741" text="RED ZONE">', '      <components>']  # 1.4.0_Test
    for i, (a, m, t) in enumerate(zip(SHIFT_ACTIONS, SHIFT_MODELS, SHIFT_TEXTS)):
        L.append(f'        <checkbox action="{a}" id="{762 + i}" model="{m}" text="{t}" />')
    L += [f'        <label id="770" model="{TEXT_SHIFT}" />',
          '      </components>', '    </hmiState>', '  </hmiStates>', '  </pluginApp>', '</pluginApps>']
    text = '\n'.join(L) + '\n'
    ET.fromstring(text.encode('utf-8'))  # well-formed
    return text


if __name__ == '__main__':
    open(sys.argv[1], 'w', encoding='utf-8', newline='\n').write(build())
