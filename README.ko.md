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

**Launchpad 보기**: 패드에 노트 번호와, 선택된 경우 velocity가 표시된다(밝기가 velocity를 따른다).
| 레이아웃 | 노트 |
|---|---|
| Session / Programmer (11-89) | `노트 = 10 x 행 + 열`, 1행이 맨 아래. 오른쪽 둥근 패드는 Scene 버튼(19, 29 … 89)이다. |
| User 1 drum (36-99) | 왼쪽 절반 36-67, 오른쪽 절반 68-99, 한 줄에 4개씩 위로 올라간다. MIDI 모니터로 장비와 맞는지 확인할 것(왼쪽 아래 패드 = 36, C1). |

Launchpad에서는 velocity가 색상 번호이고, 채널이 점등 방식을 정한다(장비의 Programmer's Reference 참고).
Launchpad 보기에서는 **Absolute** 모드를 쓴다. Relative 모드는 모든 노트를 옮겨 버린다.

건반 선택과 보기 설정은 프리셋이나 Live 세트와 함께 저장된다. 다만 선택은 호스트 파라미터가 아니므로 오토메이션은 되지 않는다.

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

모든 파라미터는 오토메이션할 수 있다(Configure로 Live 컨트롤에 매핑 가능).
왼쪽 위 LED는 출력이 동작 중일 때 켜진다.

## 빌드

```powershell
cmd /c build.bat
```

필요한 도구: VS 2022 Build Tools, CMake, Ninja.
JUCE는 `../LoopbackMixer/JUCE`가 있으면 그것을 쓰고, 없으면 configure 때 JUCE 8.0.4를 자동으로 내려받는다.
다른 위치의 JUCE를 쓰려면 `-DJUCE_DIR=<경로>`를 지정한다.

> 이전 이름은 MidiPulse다. 플러그인 ID는 그대로 유지했으므로 MidiPulse로 저장한 Live 세트도 그대로 열린다.

- `build/AbleChordTest_artefacts/Release/AbleChordTest.exe`: 타이밍 엔진 오프라인 테스트(26개)
- `build/AbleChordShot_artefacts/Release/AbleChordShot.exe out.png [rel] [lp] [drum]`: UI 스냅샷 렌더
