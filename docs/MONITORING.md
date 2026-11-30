# 로컬 월드 모니터링

## 실행

1. 변경된 게임을 직접 빌드하고 기본 마을 테스트 또는 `--tutorial`로 실행한다.
2. 첫 JSON 내보내기에 성공하면 게임이 Python 모니터 서버를 자동으로 시작하고 기본 브라우저를 연다.
3. 주소는 `http://127.0.0.1:8899/`다. 자동 실행이 실패하면 프로젝트의 `monitoring/start-monitor.cmd`를 실행한다.

자동 실행은 실행 파일 위치 또는 작업 폴더의 상위 경로에서 monitoring/server.py를 찾는다. 실행 파일을 따로 배포할 때도 monitoring 폴더를 함께 포함한다.
8899에 이미 같은 모니터 서버가 실행 중이면 기존 서버를 사용하여 브라우저를 연다.
자동 실행의 서버 콘솔은 숨겨진다. 게임 종료 후에도 서버는 유지되므로 완전히 종료하려면 작업 관리자에서 해당 server.py Python 프로세스를 종료한다.

Python 3가 필요하며 추가 패키지는 없다. 이 PC에는 Python 실행 경로가 확인되었다.
서버 종료는 서버 콘솔에서 Ctrl+C를 사용한다. 브라우저를 닫아도 서버는 계속 실행된다.
기존 포트가 사용 중이면 `start-monitor.cmd --port 8900`으로 실행한다.
직접 실행은 `python monitoring/server.py`이며 `--no-browser` 옵션으로 자동 창 열기를 생략할 수 있다.
HTML 파일을 더블클릭하는 대신 로컬 서버 주소를 사용해야 자동 JSON 수신이 가능하다.

## 연결 구조

게임 → `%LOCALAPPDATA%\SimpleGame\Monitoring\state.json` → 로컬 HTTP 서버 → HTML 대시보드.

게임은 Draw 호출 시 실제 시간 기준 최대 초당 1회 상태 스냅샷을 생성한다.
UTF-8 JSON을 임시 파일에 기록한 후 교체하여 중간 상태를 읽지 않게 한다.
마지막 파일만 유지하며 성능 JSONL과 별도다. 게임을 재시작하면 process_id로 세션을 구별한다.
초당 파일 쓰기 비용과 실패 수는 기존 프로파일링 JSONL에 추가 기록한다.

브라우저는 `/api/state`에서 JSON 메시지를 요청한다. 요청 완료 후 1초 간격으로 다시 요청하며 요청 시간 제한은 3초다.
메시지는 변경분이 아닌 전체 스냅샷이다. HTTP 서버는 127.0.0.1에만 바인딩한다.
동시에 여러 브라우저에서 조회해도 게임이 내보내는 빈도는 늘어나지 않는다.
게임 상태를 바꾸는 명령은 제공하지 않는다.

## 화면

- 전체 NPC·생존 NPC·요괴·일반 산적·고유 적대 NPC·야생 짐승 수.
- 마을별 인구·위험 반응 중인 주민 수·분위기·성향·소문.
- NPC별 소속·행동·성격·작업·체력·좌표·목표·현재 대사, 검색과 필터.
- 원본 JSON 조회 및 현재 수신 JSON 다운로드.
- 대화·일시정지 표시와 갱신 시간. 5초 이상 오래됐거나 수신 실패가 발생하면 지연/종료로 표시하고 마지막 데이터는 유지한다.

현재 실제 마을은 솔내골 하나다. 마을 정보는 villages 배열이며 화면은 복수 마을을 표시할 수 있지만 다른 마을의 게임 데이터는 아직 없다.
솔내골 인구는 해당 마을 소속 생존 NPC 수다. 외곽 고유 적대 인물 3명은 제외하며 시작 인구는 23명이다.
외곽 NPC는 village_id=null로 구분한다. 위치가 이동해도 소속이 바뀌지는 않는다.
요괴는 생존 비인간 Enemy 수, 일반 산적은 생존 인간 Enemy 수다. 고유 적대 NPC는 NPC 집계에도 포함되므로 합계에 중복 가산하지 않는다.
combat_units_alive는 요괴 + 일반 산적 + 고유 적대 NPC다. 현재 최초 값은 55이며 NPC 총수는 26이다.
삭제 요청 중인 Actor는 생존 집계 및 NPC 목록에서 제외한다. 패배한 고유 NPC는 목록에 남아 패배로 표시한다.

분위기는 주민의 경계·피신·전투 상태와 봉인 단계로 계산한다.
성향은 마을 설정이며, 소문은 의뢰 단계에 맞는 이야기 문구다. NPC 간 소문 전파나 별도의 사회 시뮬레이션 수치는 아직 없다.
기존 경험치 사냥터 `--hunting`은 NPC 마을 모니터를 내보내지 않는다. 이 모드 실행 시 이전 마을 파일이 남아 있어도 갱신 시각으로 지연 상태를 표시한다.
현재 상태 파일은 단일 게임 인스턴스를 기준으로 한다. 여러 게임 실행은 같은 파일을 교체하므로 한 개만 실행한다.

## JSON 메시지 계약

NPC 간 교류는 state_id=interact, state=교류로 표시한다. 기존 state_id 의미는 유지한다.
npcs[].interaction은 교류하지 않을 때 null이고, 교류 중에는 partner_actor_id, partner_name, label, phase(approaching/talking), remaining_seconds를 제공한다.
remaining_seconds는 만난 뒤의 3초 교류 시간이며 접근 중에는 3초로 유지한다. 브라우저 상태 열에서 상대와 단계를 확인한다.

schema_version=1, message_type=world_snapshot. 기존 키의 의미를 변경할 때 스키마 버전을 올린다.

| 필드 | 의미·단위 |
|---|---|
| sequence | 스냅샷 캡처 시 증가하는 메시지 번호. 작업 제출·파일 쓰기 실패 시 누락 가능 |
| updated_at_unix_ms | 스냅샷 생성 시각, Unix 밀리초 |
| process_id | 게임 프로세스 ID |
| scene / map_size | village_test 또는 tutorial / 한 축의 월드 크기 |
| simulation_paused | 대화·메뉴·사망·일시정지 등으로 시뮬레이션이 멈췄는지 |
| quest_stage / quest_reported | 기존 의뢰 단계 / 완료 보고 여부 |
| counts | npc_total, npc_alive, hostile_npc_alive, monsters_alive, bandits_alive, combat_units_alive, quest_targets_alive, wildlife_alive: 개체 수 |
| villages[] | id, name, population, alarmed_residents, mood, tendency, assessment_source, rumors[] |
| npcs[] | actor_id, content_id, name, village_id, personality, work, state, state_id, behavior_profile, active, walking, alive, hostile, health, position, home, goal, dialogue |

NPC position/home/goal은 `{x,y}` 월드 좌표다. 화면 좌표가 아니다.
state는 한국어 표시, state_id는 idle / move_route / work / talk / alert / flee / combat / return_home / defeated다.
behavior_profile은 civilian / trader / guard / timid_guard / hunter / bandit / scout / robber다.
튜토리얼의 정적 NPC는 빈 성격·작업을 가질 수 있고 content_id는 tutorial_npc_번호다.
초기 대기·작업 중 goal은 마지막 이동 목표일 수 있다. 전체 정지 여부는 simulation_paused를 함께 확인한다.

## 직접 확인할 항목

게임 빌드·실행·브라우저 화면 검증은 수행하지 않았다.

1. 시작 상태의 NPC 26명, 솔내골 인구 23명, 요괴 40마리·일반 산적 12명·고유 적대 NPC 3명이 표시되는지.
2. NPC 이동·작업·대화·피신·전투·패배와 좌표가 다음 스냅샷에 반영되는지.
3. 몬스터 처치·재등장, 봉인 복구, N 초기화 후 숫자와 마을 분위기가 바뀌는지.
4. 게임 종료 후 5초 이내 지연/종료 표시, 재실행 후 자동 재연결이 되는지.
5. 필터·검색·JSON 저장이 동작하는지. 게임 없이 열었을 때 대기 상태가 표시되는지.
6. 모니터를 열기 전후 기존 FPS와 cpu_monitor_capture_ms·monitor_worker_elapsed_ms를 구분해 비교하는지.

## 비동기 파일 내보내기

Draw에서는 최대 초당 한 번 상태를 값으로 복사한다. JSON 변환·파일 저장·교체와 최초 브라우저 실행은 작업 스레드에서 수행한다. world_snapshot 메시지 형식(schema_version=1)은 유지한다.
한 작업이 끝나지 않았으면 해당 주기는 건너뛰고 다음 주기에 최신 상태를 캡처한다. 파일 지연 시 브라우저의 기존 지연 표시를 유지한다. 무제한 큐나 스레드는 생성하지 않는다.
종료 시 진행 중인 작업을 기다리고 회수한다. 맵 초기화와 NPC 삭제가 진행돼도 작업은 Actor를 참조하지 않는다.
성능 JSONL은 schema_version=2이며 기존 cpu_monitor_snapshot_ms는 samples=0으로 남긴다. 새 키의 단위와 비교 방법은 PROFILING.md를 따른다. 콘솔 요약과 출력 주기는 그대로 유지한다.
