#!/usr/bin/env python3
"""Writes CarPlayMenu_ALL_Texts.zip (the plugin's text database, TextDBFile in CarPlayMenu.manifest): one <language>.txt per HMI
language, lines "id=text"; 100000 is the language name. The ids are the textId of the textIdModels in CarPlayMenu.xml. English in
every language but Korean (v1.9.09: ko-KR.txt and ko.txt from KO) and Simplified Chinese (v2.0: zh-CN.txt and zh.txt from ZH). Run by build.sh."""
import sys, zipfile

from pathlib import Path as _P
_VER = (_P(globals().get('__file__', 'src/texts.py')).resolve().parent.parent / 'VERSION').read_text().strip()

TEXTS = {
    1: 'CarPlay Advanced',  # CPA Refine 1.1.1 (the owner): the app's name without "Settings", in every language
    # rows, in menu order (submenus indented)
    2: 'Full-screen CarPlay',
    5: 'CarPlay directions in HUD',
    46: '> Setup',  # v1.5.02: the folder buttons' own texts with a leading "> " (the pages' titles keep the plain ones)
    36: 'Setup',  # v1.5
    34: 'Copy logs to USB',  # v1.4
    35: 'Install update from USB',  # v1.4
    # 32: 'Restart CarPlay (Setup)': taken out in v1.5.03 (car 2026-12-01: no new CarPlay session after it; id kept unused)
    45: 'Restart head unit',  # v1.5.02 (usb.sh reboot, through mm-ipod)
    # 41-44, 47: the v1.5 test builds' Tests folder (left out of the release; ids kept unused)
    52: '> Debug logs',
    18: 'Debug logs',  # v1.3: was 'HUD effects' (only the two debug logs left since v1.1)
    19: 'Fill toward the turn',
    20: 'Blink near the turn',
    21: 'Effect colour',
    22: 'Orange',
    23: 'Grey',
    24: 'White',
    25: 'HUD debug log',
    33: 'Debug log',  # v1.9.09: one row in Setup for both logs (debug_log and hud_debug); 'CarPlay debug log' up to v1.9.08
    51: '> Car and HUD type',
    26: 'Car and HUD type',
    27: 'Other (automatic)',  # v1.9.06 (Automatic up to v1.9.05; last in the list)
    28: 'BMW 6WA cluster',
    29: 'BMW 6WB cluster',
    30: 'BMW 6WB cluster + HUD',
    31: 'MINI',
    37: 'MINI + HUD',  # v1.5 (ghackt 1.5.3)
    63: 'BMW G series (Ethernet cluster)',  # v1.9.01 (switch kombi_g)
    # 38 'Show the next turn' (v1.5, ghackt 1.5.4) and 39 'Shorten long street names' (v1.5): out in v1.8.03 (ids kept unused)
    59: 'HUD: arrival time instead of time left',  # v1.8.03, Setup (v1.9.18: was Time left before street name)
    60: 'Street name and drive time (off navi)',
    61: 'Compass (off navi)',
    62: 'Song title on change',
    # 40: 'Lanes in cluster lane row': v1.5 test builds only (the lane row taken out; id kept unused)
    48: '> iDrive control',
    9: 'iDrive control',
    3: 'Enable knob tilts',
    49: '> Touchpad',
    10: 'Touchpad',
    4: 'Enable touchpad',
    11: 'Tap touchpad as click',
    50: '> Touchpad sensitivity',
    12: 'Touchpad sensitivity',
    13: 'Low',
    14: 'Medium',
    15: 'High',
    7: 'Two fingers tap to back',
    16: 'Enable rotation as zoom',
    # 54-57: the Tests folder (v1.6-v1.6.04: '> Tests', 'Tests', the pixel pattern, the distance bar; out in v1.6.05; v1.6.06-v1.6.08:
    # '> Tests', 'Tests', the bar scale / bar range test; out in v1.6.09; v1.7.01: the HUD lane cell test; v1.7.04: lane alignment; v1.7.05: lane cell)
    54: '> Tests',  # v1.7.01: the owner's Tests folder again (tools/tests_menu.py)
    55: 'Tests',
    # 56 (Test: lane cell, v1.7.01-v1.7.08) and 58 (Test: picture mask, v1.7.03-v1.7.08): out in v1.7.09, their tests done; back in
    # v1.7.10 for the new tests
    # 56 (Test: quick) and 58 (Test: cluster lanes): v1.7.10-v1.7.11, out in v1.7.12, their tests done
    57: 'Test: separators (30 s)',  # v1.9.06 (v1.8.02: Test: v1.8.02) (v1.8.01: Test: street texts) (v1.7.13: Test: camera warning; v1.7.12: Test: HUD text shift; v1.7.10-11: Test: HUD texts; v1.7.09: Test: lane probe)
    # v1.9.09: the Tests folder's two new rows (tools/tests_menu.py)
    67: 'Test: type 0 vs 4 (1 min)',
    68: 'Force transmission type 4',
    69: 'Test: picture swap (70 s)',  # v1.9.12-18: Test: bitmap HUD; v2.0 the picture swap (bgswap)
    66: 'Display',  # v1.9.09: Setup's header over the four display rows
    # v1.9.09: the descriptions on the right of each row (raPreviewModel states in CarPlayMenu.xml)
    70: 'CarPlay fills the whole screen instead of a window. Applies after a restart.',
    71: "Shows the iPhone's next turn as an arrow in the cluster and HUD.",
    72: 'Car type, what the cluster and HUD show, and the debug log.',
    73: 'Copies the logs to the USB stick. Wait a few seconds after the tick before you take it out.',
    74: 'Installs the newest CPA_own folder on the USB stick. The head unit restarts by itself when it is done.',
    75: 'Restarts the head unit. Takes about a minute: do it while parked.',
    76: 'Knob tilts, touchpad and knob zoom in CarPlay.',
    77: 'The version installed.',
    78: 'Pick your car. Use Other only if yours is not in the list.',
    79: 'The HUD picture shows the arrival time instead of the time left (default: the time left).',
    80: 'Without a route: the area, the road and the drive time.',
    81: 'Without a route: a compass in the picture box.',
    82: "Shows a new song's title for 5 seconds.",
    83: 'Logs every CarPlay message and every cluster and HUD call, for bug reports. Fully on from the next CarPlay connection.',
    84: 'Fully digital cluster, no HUD.',
    85: 'Fully digital cluster with a windscreen HUD.',
    86: 'MINI with one display for the arrows: no HUD, or an analogue cluster with a HUD.',
    87: 'Analogue dials with a colour screen between them.',
    88: 'MINI digital cluster with a HUD: the arrows in both.',
    89: 'BMW G series with the Ethernet cluster.',
    90: 'Finds the car by itself and can guess wrong: pick yours above if it is listed.',
    91: 'Tilt the knob to move around in CarPlay.',
    92: "Use the controller's touchpad in CarPlay.",
    93: 'Turn the knob to zoom the CarPlay map.',
    94: 'Swipe on the touchpad to move around in CarPlay.',
    95: 'Tap the touchpad to select, like pressing the knob.',
    96: 'How far one swipe moves.',
    97: 'Tap with two fingers to go back.',
    # the Tests folder (owner's menu only)
    98: 'Separator samples in the street line, 30 s. Parked, no route.',
    99: 'One scene drawn 10 times with type 0 and 10 times with type 4; the times go to the log. Parked, Debug log on.',
    100: 'Sends every cluster and HUD call as type 4 until you switch it off. Applies after Restart head unit.',
    101: "Tests for the owner's car.",
    102: 'A HUD picture put in without emptying its cell first, then without waiting for it, then as today (twice). Orange in the ring = the old one shows. Parked, no route; film the HUD.',
    103: 'Test: sample screens (2 min)',  # v1.9.13-18: Test: bitmap cluster; v2.0 the README's screens for photos (demotest)
    104: 'The README screens on the cluster and HUD for photos: 0 s no route, 15 s song, 25 s departure, 37 s far, 49 s near, 61 s now, 73 s roundabout, 88 s arrival. Parked, no route.',
    105: 'Test: headlights (2 min)',  # v1.9.14
    106: 'Polygon and bitmap lanes by day and night, then the HUD off and on. Parked, no route; film the HUD and follow the street line.',
    107: 'HUD bitmap guidance',  # v1.9.16
    108: 'The HUD shows the guidance as one full-colour picture: the turn, the turn after it or the time and distance left, and the lanes. The cluster stays as it is.',  # v1.9.16
    109: 'HUD night colours',  # v1.9.16
    110: '> HUD night colours',  # v1.9.16
    111: 'The colours of the HUD bitmap at night (headlights on). Changes show within 5 s.',  # v1.9.16
    112: 'Day colours dimmed',  # v1.9.16
    113: 'Stock look (orange and white)',  # v1.9.16
    114: 'Orange and sky blue',  # v1.9.16
    115: 'White and sky blue, a little darker than by day.',  # v1.9.16
    116: 'Like the BMW navigation at night: orange, the way to go white.',  # v1.9.16
    117: 'Orange like the BMW navigation; the turn now and the recommended lanes sky blue, as by day.',  # v1.9.16
    53: 'Version: CPA_own',  # v1.6: the main page's last row (action 207, model 209 / 210); the version is added from VERSION below
}
TEXTS[53] += ' v' + _VER

# v1.9.09 (the owner, 2026-12-13): a head unit set to Korean reads ko-KR.txt / ko.txt (as shinjy0720's MINI build does, seen in a
# car): the menu and its descriptions in Korean only. Every other language keeps the English. A key missing here is English there.
KO = {
    100000: '한국어',
    1: 'CarPlay Advanced',  # CPA Refine 1.1.1: the app's name in English (the owner)
    2: '전체 화면 CarPlay',
    5: 'HUD에 CarPlay 길 안내',
    46: '> 설정',
    36: '설정',
    34: '로그를 USB로 복사',
    35: 'USB로 업데이트 설치',
    45: '헤드유닛 다시 시작',
    33: '디버그 로그',
    51: '> 차종과 HUD',
    26: '차종과 HUD',
    27: '기타 (자동)',
    28: 'BMW 6WA 계기판',
    29: 'BMW 6WB 계기판',
    30: 'BMW 6WB 계기판 + HUD',
    31: 'MINI',
    37: 'MINI + HUD',
    63: 'BMW G 시리즈 (이더넷 계기판)',
    66: '표시',
    18: '디버그 로그',
    52: '> 디버그 로그',
    19: '회전이 가까우면 채우기',
    20: '회전 근처에서 깜빡이기',
    21: '효과 색',
    22: '주황',
    23: '회색',
    24: '흰색',
    25: 'HUD 디버그 로그',
    59: 'HUD에 남은 시간 대신 도착 시각',
    60: '경로 없을 때 도로와 주행 시간',
    61: '경로 없을 때 나침반',
    62: '노래가 바뀌면 제목',
    48: '> iDrive 조작',
    9: 'iDrive 조작',
    3: '노브 기울이기',
    49: '> 터치패드',
    10: '터치패드',
    4: '터치패드 쓰기',
    11: '터치패드 탭으로 선택',
    50: '> 터치패드 감도',
    12: '터치패드 감도',
    13: '낮음',
    14: '보통',
    15: '높음',
    7: '두 손가락 탭으로 뒤로',
    16: '노브 돌려 지도 확대',
    54: '> 시험',
    55: '시험',
    57: '시험: 구분 기호 (30초)',
    67: '시험: type 0 대 4 (1분)',
    68: '전송 type 4 고정',
    69: '시험: 그림 바꾸기 (70초)',
    53: '버전: CPA_own',
    70: 'CarPlay를 창 대신 화면 전체로 보여 줍니다. 재시작 뒤 적용됩니다.',
    71: '아이폰의 다음 회전을 계기판과 HUD에 화살표로 보여 줍니다.',
    72: '차종, 계기판과 HUD에 보여 줄 것, 디버그 로그를 정합니다.',
    73: '로그를 USB에 복사합니다. 체크가 뜬 뒤 몇 초 기다렸다가 빼세요.',
    74: 'USB에서 가장 새 CPA_own 폴더를 설치합니다. 끝나면 헤드유닛이 저절로 다시 시작합니다.',
    75: '헤드유닛을 다시 시작합니다. 약 1분 걸리니 주차 중에 하세요.',
    76: 'CarPlay에서 노브 기울이기, 터치패드, 노브 확대를 정합니다.',
    77: '설치된 버전입니다.',
    78: '내 차종을 고르세요. 목록에 없을 때만 기타를 고릅니다.',
    79: 'HUD 그림에 남은 시간 대신 도착 시각을 보여 줍니다 (기본: 남은 시간).',
    80: '경로가 없을 때 동네, 도로, 주행 시간을 보여 줍니다.',
    81: '경로가 없을 때 그림 칸에 나침반을 보여 줍니다.',
    82: '노래가 바뀌면 제목을 5초 동안 보여 줍니다.',
    83: '문제 보고용으로 CarPlay 메시지와 계기판·HUD 호출을 모두 기록합니다. 다음 CarPlay 연결부터 전부 적용됩니다.',
    84: '디지털 계기판, HUD 없음.',
    85: '디지털 계기판과 앞유리 HUD.',
    86: '화살표 화면이 하나인 MINI: HUD 없음, 또는 아날로그 계기판 + HUD.',
    87: '바늘 계기판 가운데에 컬러 화면이 있는 차.',
    88: 'HUD가 있는 MINI 디지털 계기판: 두 곳 모두에 화살표.',
    89: '이더넷 계기판을 쓰는 BMW G 시리즈.',
    90: '차를 스스로 알아내지만 틀릴 수 있습니다. 목록에 있으면 위에서 고르세요.',
    91: '노브를 기울여 CarPlay 안에서 움직입니다.',
    92: '컨트롤러 터치패드를 CarPlay에서 씁니다.',
    93: '노브를 돌려 CarPlay 지도를 확대·축소합니다.',
    94: '터치패드를 밀어 CarPlay 안에서 움직입니다.',
    95: '터치패드를 톡 치면 노브를 누른 것처럼 선택합니다.',
    96: '한 번 밀 때 얼마나 움직일지 정합니다.',
    97: '두 손가락으로 톡 치면 뒤로 갑니다.',
    98: '길 이름 줄에 구분 기호 견본을 30초 보여 줍니다. 주차 중, 경로 없이.',
    99: '같은 장면을 type 0과 type 4로 10번씩 그리고 걸린 시간을 로그에 남깁니다. 주차 중, 디버그 로그 켜고.',
    100: '끌 때까지 계기판·HUD 호출을 모두 type 4로 보냅니다. 헤드유닛 다시 시작 뒤 적용됩니다.',
    101: '주인 차에서만 쓰는 시험입니다.',
    102: 'HUD 그림을 칸 비우기 없이, 비우기 답을 안 기다리고, 지금 방식으로 넣어 봅니다(두 번). 고리 안팎에 주황이 보이면 옛 그림이 비침. 주차 중, 경로 없이, HUD 촬영.',
    103: '시험: 샘플 화면 (2분)',
    104: 'README 사진용 화면을 계기판·HUD에 띄웁니다: 0초 경로 없음, 15초 노래, 25초 출발, 37초 먼 단계, 49초 가까운 단계, 61초 지금 단계, 73초 회전교차로, 88초 도착. 주차 중, 경로 없이.',
    105: '시험: 전조등 (2분)',
    106: '도형 차선과 비트맵 차선을 밤낮으로, 그다음 HUD 껐다 켜기. 주차 중, 경로 없이, HUD 촬영, 길 이름 줄 안내대로.',
    107: 'HUD 비트맵 길 안내',
    108: 'HUD에 길 안내를 풀컬러 그림 한 장으로 보여 줍니다: 회전, 그다음 회전 또는 남은 시간과 거리, 차선. 계기판은 그대로입니다.',
    109: 'HUD 밤 색',
    110: '> HUD 밤 색',
    111: '밤(전조등 켜짐)에 HUD 비트맵의 색입니다. 바꾸면 5초 안에 보입니다.',
    112: '낮 색 어둡게',
    113: '순정 맞춤 (주황·흰색)',
    114: '주황 + 하늘색',
    115: '흰색과 하늘색을 낮보다 조금 어둡게.',
    116: '순정 내비의 밤처럼: 주황, 갈 길은 흰색.',
    117: '순정처럼 주황, 지금 회전과 추천 차선은 낮과 같은 하늘색.',
}
KO[53] += ' v' + _VER
# v2.0 (issues #4 and #5, 6WB cars in China; the owner, 2026-12-14 18:19): a head unit set to Simplified Chinese reads zh-CN.txt (the
# name st1ng's build uses; zh.txt as well, as ko-KR / ko): the menu in Chinese (Claude's translation; not seen in a car yet). The
# owner's test rows stay English. A key missing here is English there.
ZH = {
    100000: '简体中文',
    1: 'CarPlay Advanced',  # CPA Refine 1.1.1
    2: '全屏 CarPlay',
    3: '启用旋钮拨动',
    4: '启用触控板',
    5: 'HUD 显示 CarPlay 导航',
    7: '双指轻点返回',
    9: 'iDrive 控制',
    10: '触控板',
    11: '轻点触控板即选择',
    12: '触控板灵敏度',
    13: '低',
    14: '中',
    15: '高',
    16: '旋转旋钮缩放',
    18: '调试日志',
    19: '接近转弯时填充',
    20: '接近转弯时闪烁',
    21: '效果颜色',
    22: '橙色',
    23: '灰色',
    24: '白色',
    25: 'HUD 调试日志',
    26: '车型与 HUD',
    27: '其他（自动）',
    28: 'BMW 6WA 仪表',
    29: 'BMW 6WB 仪表',
    30: 'BMW 6WB 仪表 + HUD',
    31: 'MINI',
    33: '调试日志',
    34: '复制日志到 USB',
    35: '从 USB 安装更新',
    36: '设置',
    37: 'MINI + HUD',
    45: '重启主机',
    46: '> 设置',
    48: '> iDrive 控制',
    49: '> 触控板',
    50: '> 触控板灵敏度',
    51: '> 车型与 HUD',
    52: '> 调试日志',
    53: '版本: CPA_own',
    59: 'HUD: 显示到达时间而非剩余时间',
    60: '无路线时显示道路和行驶时间',
    61: '无路线时显示指南针',
    62: '切歌时显示歌名',
    63: 'BMW G 系列（以太网仪表）',
    66: '显示',
    70: 'CarPlay 占满整个屏幕，而不是一个窗口。重启后生效。',
    71: '在仪表和 HUD 上以箭头显示 iPhone 的下一个转弯。',
    72: '车型、仪表和 HUD 显示的内容，以及调试日志。',
    73: '将日志复制到 U 盘。打勾后请等几秒再拔出。',
    74: '安装 U 盘中最新的 CPA_own 文件夹。完成后主机会自动重启。',
    75: '重启主机。约需一分钟：请在停车时进行。',
    76: 'CarPlay 中的旋钮拨动、触控板和旋钮缩放。',
    77: '已安装的版本。',
    78: '请选择您的车型。只有列表中没有时才选“其他”。',
    79: 'HUD 图片显示到达时间而非剩余时间（默认：剩余时间）。',
    80: '无路线时：显示区域、道路和行驶时间。',
    81: '无路线时：在图片框中显示指南针。',
    82: '换新歌时显示歌名 5 秒。',
    83: '记录每条 CarPlay 消息以及仪表和 HUD 的每次调用，用于问题报告。从下次 CarPlay 连接起完全生效。',
    84: '全数字仪表，无 HUD。',
    85: '全数字仪表，带挡风玻璃 HUD。',
    86: '只有一个箭头显示屏的 MINI：无 HUD，或指针仪表加 HUD。',
    87: '两个指针表盘之间有彩色屏幕的车。',
    88: '带 HUD 的 MINI 数字仪表：两处都显示箭头。',
    89: '使用以太网仪表的 BMW G 系列。',
    90: '自动识别车型，可能识别错误：如果您的车在上面的列表中，请直接选择。',
    91: '拨动旋钮在 CarPlay 中移动。',
    92: '在 CarPlay 中使用控制器的触控板。',
    93: '旋转旋钮缩放 CarPlay 地图。',
    94: '在触控板上滑动以在 CarPlay 中移动。',
    95: '轻点触控板即选择，如同按下旋钮。',
    96: '每次滑动移动的距离。',
    97: '双指轻点返回。',
    107: 'HUD 位图导航',
    108: 'HUD 以一张全彩图片显示导航：转弯、下一个转弯或剩余时间和距离，以及车道。仪表不变。',
}
ZH[53] += ' v' + _VER
LANGS = ['de', 'en-UK', 'en-US', 'es-ES', 'es-US', 'fr-CA', 'fr-FR', 'it', 'nl-NL', 'pt', 'ru']
KO_LANGS = ['ko-KR', 'ko']  # v1.9.09
ZH_LANGS = ['zh-CN', 'zh']  # v2.0


def main(out):
    body = '100000=English\n' + ''.join('%d=%s\n' % (k, TEXTS[k]) for k in sorted(TEXTS))
    ko = ''.join('%d=%s\n' % (k, KO.get(k, TEXTS.get(k))) for k in sorted(set(TEXTS) | {100000}))
    zh = ''.join('%d=%s\n' % (k, ZH.get(k, TEXTS.get(k))) for k in sorted(set(TEXTS) | {100000}))
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for lang in LANGS:
            z.writestr(zipfile.ZipInfo('%s.txt' % lang, (2026, 11, 11, 0, 0, 0)), body.encode('utf-8'), zipfile.ZIP_DEFLATED)
        for lang in KO_LANGS:
            z.writestr(zipfile.ZipInfo('%s.txt' % lang, (2026, 11, 11, 0, 0, 0)), ko.encode('utf-8'), zipfile.ZIP_DEFLATED)
        for lang in ZH_LANGS:
            z.writestr(zipfile.ZipInfo('%s.txt' % lang, (2026, 11, 11, 0, 0, 0)), zh.encode('utf-8'), zipfile.ZIP_DEFLATED)


if __name__ == '__main__':
    main(sys.argv[1])
