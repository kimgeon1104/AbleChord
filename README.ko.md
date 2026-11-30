# AbleChord

[English](README.md) | **한국어**

Ableton Live용 VST3 플러그인. 지정한 pitch와 velocity의 MIDI 노트를 정해진 주기로 계속 내보낸다.
출력할 음은 건반에서 직접 고르며 C-2부터 G8까지 128키 전부를 여러 개 선택할 수 있다(키마다 velocity 따로 지정).
동작 모드는 Hold, Release, Always 세 가지다.
속도는 Hz로 직접 정하거나 Live 템포에 동기화할 수 있다.

## 설치 (Windows, 64-bit)

1. [Releases](../../releases)에서 `AbleChord-<버전>-win64-vst3.zip`을 받아 압축을 푼다.
2. 안에 있는 `AbleChord.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사한다(관리자 권한 필요).

직접 빌드했다면 관리자 PowerShell을 저장소 폴더에서 열고 다음을 실행한다.

```powershell
Copy-Item -Recurse -Force ".\build\AbleChord_artefacts\Release\VST3\AbleChord.vst3" "C:\Program Files\Common Files\VST3\"
```

Live에서 Options → Preferences → Plug-ins로 가서 VST3 System Folder를 켜고 Rescan한다.

## Ableton에서 연결하기

Live에는 VST용 "MIDI 이펙트" 슬롯이 없다. 그래서 AbleChord는 **인스트루먼트로 로드**되고
(오디오는 무음), 생성한 MIDI는 다른 트랙에서 받아 쓴다.

1. **트랙 A**(MIDI 트랙)에 AbleChord를 넣는다. 입력 키보드나 클립은 이 트랙으로 보낸다.
2. **트랙 B**(MIDI 트랙)에 실제로 소리를 낼 악기를 넣는다.
3. 트랙 B의 *MIDI From*을 `A-MIDI` → 두 번째 칸에서 `AbleChord`로 설정한다. Monitor는 **In**으로 둔다.
4. Always 모드만 쓸 때는 트랙 A에 입력이 없어도 된다.

## 파라미터

### Trigger
| 항목 | 설명 |
|---|---|
| **Mode: Hold** | 입력 키를 누르고 있는 동안 반복 출력한다. 키를 모두 떼면 멈춘다. |
| **Mode: Release** | 아래 두 토글의 조합으로 동작한다. |
| ↳ Fire on Release | On: 키를 **뗄 때** 출력한다. Off: 키를 누를 때 시작한다. |
| ↳ Latch until next | On: 다음 입력이 들어올 때까지 계속 출력한다. Off: 유지하지 않는다. |
| **Mode: Always** | 입력과 관계없이 항상 출력한다. |
| Pitch Mode: Absolute | 입력 음높이는 무시한다. 입력 신호가 들어오면 건반에서 선택한 음을 그대로 출력한다. |
| Pitch Mode: Relative | 기준 입력값은 **C2**다. 선택한 건반이 C2에서 떨어진 만큼(+/−) 입력 노트를 옮겨서 출력한다. 예를 들어 C2, E2, G2(0, +4, +7)를 선택하고 D3를 치면 D3, F#3, A3가 나간다. 입력이 아직 없으면 C2를 입력으로 간주한다. |
| Poly input | 켜면(기본값) 누르고 있는 모든 키가 입력이 된다. Relative 모드에서는 키마다 선택한 건반을 그 키 기준으로 옮겨서 낸다(패드 2개 = 코드 2개). 동작 중에 누른 키는 바로 합류하고, 뗀 키는 빠진다. Multi Hold에서는 키마다 패턴이 따로 돈다. 끄면 마지막 키 하나만 쓴다. |
| Short tap = 1 hit | 기본값 Off. 첫 타격 전에 뗀 키(Tempo Sync에서 Retrigger Off, 또는 그리드를 기다리는 Multi)도 뗀 순간 한 번은 친다. |
| In-Vel Wt | 입력 velocity를 반영하는 비율이다. 0%면 Key의 velocity를 고정으로 쓴다. 100%면 `건반 vel × 입력 vel / 127`로 건반 간 비율을 유지한 채 세기를 따라간다. |

Release 모드 조합:

| Fire on Release | Latch | 동작 |
|---|---|---|
| Off | On | 누르면 시작하고, 떼도 다음 입력까지 계속 출력한다(래치). |
| On | Off | 뗄 때 한 번만 출력한다(원샷). |
| On | On | 뗄 때 시작해 다음 키를 누를 때까지 출력한다. |
| Off | Off | Hold와 같다. |

### Keys (건반 / Launchpad)
KEYS 패널 왼쪽 위에서 **Keyboard** 또는 **Launchpad** 보기를 고른다. 두 보기는 같은 선택을 편집한다.

| 조작 | 동작 |
|---|---|
| 선택 안 된 건반/패드 클릭 | 선택(*New vel* 값 적용)하고 포커스를 준다. 드래그하면 여러 개를 선택한다. |
| 선택된 건반/패드 클릭 | 포커스만 준다(흰 테두리 표시). |
| 우클릭(드래그) | 선택 해제 |
| 건반 위 막대 드래그 | velocity 설정(Keyboard 보기). 좌우로 끌면 여러 건반을 한 번에 그린다. |
| 패드 위 마우스 휠 | velocity +-1, Shift는 +-10 (Launchpad 보기) |
| `0`~`9` 입력 후 Enter | 포커스된 건반의 velocity를 설정한다. 오른쪽 위 **vel** 칸을 직접 고쳐도 된다. |
| ↑ / ↓ | velocity +-1 (Shift: +-10). Page Up / Page Down: +-10 |
| ← / →, Tab | 이전/다음 선택 건반으로 포커스 이동 |
| Delete / Backspace | 포커스된 건반 선택 해제 |
| New vel | 새로 선택하는 건반에 처음 적용할 velocity |
| Clear | 선택을 전부 해제한다. |

**Keyboard 보기**: C-2(0) ~ G8(127), 가로 스크롤. 마우스를 올리면 음 이름, 번호, 간격, velocity가 표시된다.
Relative 모드에서 파란 막대는 기준음 C2, 초록 점은 마지막 입력 노트다.

**Launchpad 보기**: KEYS 패널 위에서 모델과 레이아웃을 고른다. 패드에 노트 번호와, 선택된 경우 velocity가 표시되며,
그 velocity로 장비에서 켜지는 색으로 칠해진다. 모드와 채널 정보는 각 모델의 Novation Programmer's Reference를 따랐다.

| 모델 | 레이아웃 | 노트 |
|---|---|---|
| MK2 | Session / Programmer (11-89) | `노트 = 10 x 행 + 열`, 1행이 맨 아래. 오른쪽 열 19-89. 채널 1 고정, 2 깜빡임, 3 펄스. 맨 위 줄은 CC 104-111(표시 안 함). |
| MK2 | User 1 drum (36-107) | 왼쪽 절반 36-67, 오른쪽 절반 68-99, 한 줄에 4개씩 위로. 오른쪽 열은 위 100 ~ 아래 107. 채널 6/7/8(부트로더에서 설정). |
| MK2 | User 2 (11-89) | Session과 같은 번호, 채널 14/15/16. |
| X / Mini MK3 | Programmer mode (11-99) | 그리드 11-88, 오른쪽 열 19-89, 맨 위 줄 91-98, 로고 99. 모든 LED가 노트를 받는다. 채널 1 고정, 2 깜빡임, 3 펄스. |
| X / Mini MK3 | Custom Mode 3 drum (36-99) | 공장 기본 Custom Mode 3: 드럼 번호 36-67 / 68-99. |
| Pro MK3 | Programmer mode (1-108) | 그리드 11-88, 왼쪽 10-80, 오른쪽 19-89, 위 90-98, 로고 99, 아래 두 줄 101-108과 1-8. 모든 버튼이 노트를 받는다. 채널 1 고정, 2 깜빡임, 3 펄스. |
| Pro (2015) | Programmer layout (1-98) | 그리드 11-88과 둘레의 둥근 버튼(10x10). 이 모델의 둥근 버튼은 CC라서 노트로는 안 켜질 수 있다. 깜빡임/펄스는 SysEx가 필요하다. |
| S / Mini MK1-2 / original | X-Y layout (0-120) | `노트 = 16 x 행 + 열`, 0행이 **맨 위**. Scene 버튼 x8. 색은 `velocity = 16 x green + red + 12`(red/green 0-3). 맨 위 줄은 CC 104-111. |
| S / Mini MK1-2 / original | Drum rack layout (36-107) | MK2 User 1과 같은 번호, red/green 색. |

**색상 선택기 / 브러시**(Launchpad 보기): 색상 링과 채도/명도 삼각형, 장비 팔레트가 있다.
고른 색은 장비가 낼 수 있는 가장 가까운 색으로 바뀌고, 그 velocity가 **브러시**가 된다.

| 조작 | 동작 |
|---|---|
| 빈 패드나 다른 색 패드에서 클릭/드래그 시작 | 칠하기: 지나가는 모든 패드를 브러시 색으로 칠한다 |
| 이미 브러시 색인 패드에서 클릭/드래그 시작 | 지우기: 지나가는 모든 패드를 지운다 |
| 우클릭(드래그) | 지우기 |
| 켜진 패드 Alt+클릭 | 그 색을 브러시로 가져온다 |
| *Apply to all selected pads* | 선택된 모든 패드를 브러시 색으로 바꾼다 |

칠할지 지울지는 처음 누른 패드로 정해지며, 드래그 중에 만나는 패드의 색과는 상관없다.
128색 팔레트의 RGB 값은 MK2와 같은 표를 쓰는 QLC+의 APC mini mk2 표(Apache-2.0)에서 가져왔으며, 실제 LED 색과는 조금 다를 수 있다.

**사용자 레이아웃**(Launchpad 보기): 레이아웃 메뉴 옆 *Edit*을 누르면 레이아웃 편집기가 열린다(내장 레이아웃을 편집하면 먼저 사용자 복사본을 만든다).
셀을 클릭한 뒤 노트 번호를 입력하거나(비우면 버튼 없음), *Round button*을 체크하거나, 마우스 휠로 바꾼다.
열/행 수(최대 12 x 12)와 색 방식을 정하고, 그리드 전체에 번호를 한 번에 매기거나(`시작 + 열 x 간격 + 행 x 간격`, 왼쪽 아래부터),
내장 레이아웃에서 시작할 수 있다. 사용자 레이아웃은 메뉴의 *Custom* 아래에 나오며 플러그인과 함께 저장된다.

Launchpad 보기에서는 **Absolute** 모드를 쓴다. Relative 모드는 모든 노트를 옮겨 버린다.

건반 선택과 보기 설정은 프리셋이나 Live 세트와 함께 저장된다. 다만 선택은 호스트 파라미터가 아니므로 오토메이션은 되지 않는다.

### Multi (패턴)
KEYS 툴바의 **Multi**를 켜면 일반 트리거 모드 대신 패턴을 재생한다. 아래에 Keys와 같은 높이의 패턴 패널이 열린다.

- **레이어**: 최대 16개. 레이어마다 키 매핑이 따로 있다. 레이어를 선택하면 Keys 패널(건반 또는 Launchpad)이 그 레이어를 편집한다.
  맨 위 레이어가 우선순위가 가장 높아서, 같은 시점에 같은 pitch가 겹치면 위 레이어의 노트(velocity)가 나간다.
  이름을 더블클릭하면 이름 변경, 이름을 누른 채 끌면 순서 변경, *+ Layer* / *Delete layer*로 추가·삭제한다.
- **타임라인**: 1스텝 = 플러그인 클럭 간격(예: 120BPM에서 1/64, 또는 Rate). 빈 칸을 드래그하면 블록을 그리고, 블록을 끌면 이동,
  오른쪽 끝을 끌면 길이 조절, 우클릭하면 삭제한다. 긴 블록은 노트를 유지하고, 짧은 블록 여러 개는 깜박인다(블록이 시작될 때마다 다시 친다).
  다른 레이어에 같은 시점에 놓인 블록은 함께 나간다.
- **Steps**: 패턴 길이(1~256).
- **재생 모드**: *Hold*는 키를 누르는 동안 재생하고 떼면 멈춘다. *Trigger Mono*는 키를 떼도 한 번은 끝까지 재생한다(다시 누르면 처음부터).
  *Trigger Poly*는 누를 때마다 독립된 재생을 시작한다. *Loop while held*를 켜면 끝에 도달했을 때 키를 아직 누르고 있으면 처음부터 다시 돈다.
  끄면 한 번 돌고 멈춘다.
- **시작 싱크**(패턴 툴바, Tempo Sync + Live 재생 중일 때 동작. 아니면 누른 순간 시작):
  *Start on press*(기본값)는 바로 시작, *Start on next step*은 Live 그리드의 다음 스텝에서 시작,
  *Lock to song*은 패턴 위치가 송 포지션을 따라가므로 마디 중간에 누르면 그 스텝부터 들어가고 항상 마디와 위상이 맞는다.
- **Multi에서의 Trigger 패널**: 위의 재생 모드는 Mode가 *Hold*일 때 적용된다. *Always*는 입력 없이 패턴을 계속 반복한다
  (Absolute: 항상 같은 키, Relative: 마지막 입력 기준으로 옮김, 입력 전에는 C2 기준). *Release + Latch*: 누르면 (다시) 시작하고,
  떼도 다음 입력까지 반복한다. *Fire on Release*: 떼면 한 번 재생하고, Latch까지 켜면 뗀 순간부터 다음에 누를 때까지 반복한다.
  지금 어떤 규칙이 적용되는지는 패턴 패널 맨 아래 줄에 표시된다.
- 일반 엔진과 Multi가 바뀌거나(예: 매크로로 프리셋 전환) 트리거 규칙이 바뀔 때, 이미 누르고 있는 키와 직전 100ms 안의 탭을 넘겨주므로
  한 번 더 누르지 않아도 패턴이 바로 시작된다.
- **구간 도구**: 눈금자를 드래그하거나 *All*로 스텝 구간을 고른 뒤, 선택한 레이어 또는 전체 레이어에 적용한다: *Fill*(채우기), *Clear*(지우기),
  *Insert*(빈 스텝 삽입, 전체 레이어면 패턴도 길어짐), *Delete*(스텝 삭제), *Copy*, *Paste*(구간 시작에 붙여넣기), *Duplicate*(구간 바로 뒤에 복제).
  단축키: Ctrl+A, Ctrl+C, Ctrl+V, Ctrl+D, Delete, Insert, Esc.
- Relative pitch, 입력 velocity 가중치, 채널, LED hold는 패턴 노트에도 적용된다. Trigger 모드, Gate, Retrigger는 적용되지 않는다.
- 매크로 프리셋에 Multi 켜짐 여부와 패턴 전체가 저장되며, Multi 출력도 다른 출력처럼 전역 트랙으로 보낼 수 있다.
- **애니메이션 레이어 / GIF 불러오기**: *+ Frames*는 스텝마다 한 프레임을 갖는 레이어를 추가한다. 그 행에서 스텝을 클릭하고
  Keys 패널(Launchpad 보기 + 브러시)로 그 프레임을 칠한다. *Import GIF*(또는 창에 `.gif` 끌어다 놓기)는 애니메이션 GIF를 변환한다.
  프레임마다 현재 Launchpad 레이아웃에 맞춰 줄이고(버튼마다 영역 평균, 둥근 버튼 포함), 각 색을 장비가 낼 수 있는 가장 가까운 색으로 바꾸며
  (거의 검정이나 투명 = 꺼짐), 프레임 지연 시간을 현재 스텝 길이에 맞춰 스텝 수로 바꾼다(256스텝을 넘으면 줄인다).
  GIF는 맨 위 레이어가 되고, Multi가 켜지고 Launchpad 보기가 열린다. 프레임 사이에 색이 바뀐 패드만 다시 보낸다.

### Clock
| 항목 | 설명 |
|---|---|
| Tempo Sync | On: Live 템포에 맞춰 Division 간격으로 출력하고, 재생 중에는 마디 그리드에 정렬한다. Off: Rate(Hz)를 쓴다. |
| Division | 1/1 ~ 1/64. 점음표(.)와 셋잇단(T)도 고를 수 있다. |
| Rate | 0.1–50 Hz (Sync Off일 때만 적용) |
| Gate | 한 스텝 대비 노트 길이(%) |
| Channel | 출력 MIDI 채널 |
| Retrigger | 출력이 시작될 때 그리드를 기다리지 않고 즉시 한 번 출력한다. 직후 반 스텝 안에 오는 그리드 타격은 건너뛰어 이중 타격을 막는다. |
| Run when stopped | Sync On 상태에서 트랜스포트가 정지해 있어도 현재 템포로 계속 출력한다. |
| MIDI Thru | 입력 MIDI를 출력에도 그대로 통과시킨다. |
| LED hold | 켜면 같은 음(pitch, velocity, 채널이 모두 같음)이 반복될 때 note-off + note-on을 다시 보내지 않고 그대로 유지한다. Gate 100%와 함께 쓰면 Launchpad 패드가 깜박임 없이 계속 켜져 있다. 마지막 타격 후 약 1.5스텝 뒤에 노트가 끝난다. 기본값 Off. 플러그인 파라미터라서 오토메이션이나 매핑이 가능하다. |

모든 파라미터는 오토메이션할 수 있다(Configure로 Live 컨트롤에 매핑 가능).
왼쪽 위 LED는 출력이 동작 중일 때 켜진다.

## 매크로와 전역 트랙

### 매크로와 프리셋
매크로 노브 4개(Macro 1~4, 각 0~127)는 호스트 파라미터라서 오토메이션하거나 Live Rack 매크로에 매핑할 수 있다.
네 값의 조합이 **프리셋 주소**다.

- **Store**: 지금의 지역 설정 전체(모드, 클럭, 채널, 건반, Multi 패턴 등)를 현재 매크로 값(예: `12/0/0/0`)에 저장한다.
- 매크로가 저장된 조합에 오면 그 프리셋이 즉시 적용되고 컨트롤도 그 값으로 바뀐다.
- 프리셋이 적용된 상태에서 값을 고치면 그 프리셋에 자동 저장된다.
- 저장되지 않은 조합에서는 직전 설정이 유지된다. **Delete**는 현재 조합의 프리셋을 지운다.
- *Stored presets* 목록에서 고르면 매크로가 그 조합으로 이동한다.

프리셋은 그 AbleChord의 Live 세트/프리셋과 함께 저장된다.

매크로는 첫 네 개 파라미터라서 Live 디바이스 패널에서도 맨 앞에 나온다. 패널에 매크로만 남기려면
디바이스의 **Configure**를 누르고, 패널에서 나머지 파라미터를 하나씩 선택해 Delete로 지운다.

### 전역 트랙
Live 세트 안의 모든 AbleChord가 공유하는 **전역 트랙 128개**가 있다(Live 트랙이 아니라 내부 버스다).

| 항목 | 설명 |
|---|---|
| Name | 이 플러그인의 이름. 트랙 목록에 표시된다. |
| Register | 이 플러그인의 노트를 전역 트랙에 등록한다(Off = 등록 안 함). |
| Layer | 그 트랙에서의 우선순위(높을수록 우선). 사이드바의 **Layers** 목록에서 정한다. 호스트 파라미터(1~64)이기도 하다. |
| Output: Local | 이 플러그인 자신의 노트를 출력한다(기본값). |
| Output: Global + Track | 자신의 노트 대신, 고른 전역 트랙에 모인 노트를 합쳐서 출력한다. |
| Output: Off | 아무것도 출력하지 않는다. 등록한 트랙에 노트를 보내는 용도로만 쓸 때 고른다. |

창 **오른쪽 사이드바** 위쪽에 위 항목들이 있고, 그 아래 **Layers** 목록에 이 플러그인이 등록한 트랙(등록하지 않았으면 출력하는 트랙)의 플러그인이
카드 하나씩 표시된다. 맨 위 카드가 가장 높은 레이어이고, 이 플러그인은 테두리로 강조된다.
카드를 약 0.25초 누르고 있으면 들리는데, 그 상태로 끌어 순서를 바꾸면 트랙의 모든 플러그인 레이어가 새 순서로 바뀐다.
자기 UI에서 트랙에 등록한 플러그인은 맨 위로 들어간다.

합치는 규칙:
- 여러 플러그인이 **같은 pitch를 같은 시점에** 내고 있으면 레이어가 가장 높은 노트만 나간다(그 노트의 velocity와 채널).
  레이어가 같으면 가장 최근 노트가 이긴다. 위 레이어 노트가 끝났을 때 아래 레이어가 그 음을 잡고 있으면 아래 것이 드러난다.
- 겹치지 않는 pitch는 그대로 통과하므로, 일부만 겹치면 겹친 음만 레이어 처리된다.
- Live가 플러그인을 병렬로 처리하므로 합쳐진 출력은 **한 오디오 블록 늦게** 나간다(버퍼 크기에 따라 2~12ms).
- 삭제되거나 꺼지거나 다른 트랙으로 등록을 바꾼 플러그인의 노트는 트랙에서 해제된다.

예: AbleChord 3개. A(레이어 1)와 B(레이어 2)를 트랙 1에 등록하고 Output을 Off로, C의 출력을 Global / 트랙 1로 둔다.
Live 트랙 하나가 C를 *MIDI From*으로 받아 Launchpad로 보내면, A와 B가 같이 켠 패드는 B의 색으로 나온다.

## 빌드

```powershell
cmd /c build.bat
```

필요한 도구: VS 2022 Build Tools, CMake, Ninja.
JUCE는 `../LoopbackMixer/JUCE`가 있으면 그것을 쓰고, 없으면 configure 때 JUCE 8.0.4를 자동으로 내려받는다.
다른 위치의 JUCE를 쓰려면 `-DJUCE_DIR=<경로>`를 지정한다.

> 이전 이름은 MidiPulse다. 플러그인 ID는 그대로 유지했으므로 MidiPulse로 저장한 Live 세트도 그대로 열린다.

- `build/AbleChordTest_artefacts/Release/AbleChordTest.exe`: 타이밍 엔진 오프라인 테스트(100개)
- `build/AbleChordShot_artefacts/Release/AbleChordShot.exe out.png [rel] [lp] [drum]`: UI 스냅샷 렌더.
  `AbleChordShot.exe x bus`: 인스턴스 3개로 전역 트랙 통합 점검.
  `AbleChordShot.exe x drag`: 레이어 목록의 홀드 후 드래그 점검.
  `AbleChordShot.exe x multirt`: 실제 프로세서로 Multi 모드를 돌려 오디오 스레드 할당 점검.
  `AbleChordShot.exe x gifdump in.gif outDir`: 디코딩한 GIF 프레임을 PNG로 저장.
  `AbleChordShot.exe x macroswitch`: 매크로 프리셋 전환 직전에 누른 키로 패턴이 바로 시작되는지 점검.
  `AbleChordShot.exe x bench`: 무거운 설정 몇 가지에서 processBlock 처리 시간 측정.
  `AbleChordShot.exe x fuzz` / `x fuzzbus`: 실제 프로세서에 무작위 입력 폭주와 무작위 설정을 넣고, 출력의 중복 note-on,
  짝 없는 note-off, 시간 순서, 뗀 뒤 남는 노트, 오디오 스레드 할당, 블록 처리 시간을 점검
