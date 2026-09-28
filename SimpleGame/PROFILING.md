# 성능 프로파일링

## 수집과 파일

게임 실행 중 콘솔에 약 1초마다 기존 형식의 FPS 평균·최대와 draw call/프레임 평균·최대를 한 줄로 출력한다.
상세 JSON은 %LOCALAPPDATA%\SimpleGame\Profiling\performance-<session_id>-0.jsonl 또는 -1.jsonl에 저장한다.
프레임이 멈춘 동안에는 출력할 수 없으므로 실제 구간 길이는 콘솔의 last 값 또는 JSON의 window_ms로 확인한다.
실행별로 약 8 MiB 파일 두 개를 순환 사용한다. 이전 실행의 파일은 자동 삭제하지 않는다.
session_id는 시작 시각(Unix 밀리초)과 프로세스 ID로 구성한다. 두 파일은 sequence로 정렬해 읽는다.
파일 쓰기에 실패하면 콘솔 출력은 계속되며 이후 log_file_enabled가 false로 표시된다.
초기 로딩과 첫 렌더링은 프레임 통계에서 제외한다. GPU 결과는 비동기로 나중에 도착할 수 있다.

## AI와 도구가 읽는 규칙

- event = performance_window, schema_version = 1.
- session_id / sequence / window_end_unix_ms: 실행 구분, 구간 순서, 기록 시각.
- scene / build / gpu / process_bits / viewport_width / viewport_height: 비교 조건.
- target_fps = 60: 타이머의 목표 주기. 실제 FPS 보장이 아니다.
- fps_avg = 프레임 수 / 실제 구간 시간. fps_max = 가장 짧은 프레임 간격의 역수이며 지속 성능이 아니다.
- frame_ms_avg / frame_ms_max: 화면 교체 완료 후 계측 지점 사이의 시간.
- frame_ms_p95_approx: 0.25ms 폭 히스토그램의 95백분위 구간 상한. frame_p95_overflow=true이면 마지막 구간(약 1000ms 이상)이므로 정확한 p95로 해석하지 않는다.
- frames_over_16_667ms / frames_over_50ms: 목표 예산 초과 및 큰 끊김 횟수.
- metrics.<name>.samples: 기록 횟수. 0이면 측정/사건 없음이며, 해당 구간에서 작업이 빨랐다는 증거가 아니다.
- metrics.<name>.sum / mean / max: 해당 지표의 표본 합계 / 표본 평균 / 표본 최댓값.
- metrics.<name>.per_frame: 표본 합계 / 이 구간의 렌더 프레임 수.
- 단위는 지표 이름으로 구분한다. *_ms는 밀리초, *_bytes는 바이트, 나머지는 개수이다.
- CPU 구간은 포함 관계가 있으므로 시간을 모두 더하면 중복 계산된다.
- 측정 결과 없이 CPU/GPU 병목이나 개선 배율을 확정하지 않는다.

## 지표 사전

| 지표 | 표본과 해석 |
|---|---|
| cpu_update_ms | Update 1회 시간. 렌더 프레임 수와 호출 횟수가 다를 수 있다. |
| cpu_draw_submit_ms | Draw 1회 CPU 시간. GPU 명령 제출과 드라이버 대기가 포함될 수 있다. |
| swap_call_ms | glutSwapBuffers 호출 시간. VSync/드라이버 등의 대기 가능성을 확인한다. |
| gpu_render_ms | 비동기 GL_TIME_ELAPSED 결과. Draw 구간의 GPU 타임라인 경과 시간이며 Swap은 제외한다. |
| cpu_actor_tick_ms | Tick 그룹 처리와 삭제 정리. cpu_update_ms 안에 포함된다. |
| cpu_hierarchy_rebuild_ms | 계층 변경 이후 순회 캐시 재생성 시간. |
| cpu_cull_sort_ms | 가시 Actor 선택 및 깊이 정렬 시간. |
| cpu_obstacle_sync_ms | 장애물 변경 시 충돌 격자 동기화 시간. |
| cpu_navigation_ms | 경로 거리장 1회 생성 시간. |
| cpu_terrain_build_ms | 지형 구역 캐시 최초 생성/무효화 후 재생성 및 업로드 시간. |
| cpu_text_raster_ms | 텍스트 캐시 미스 처리 시간. 배치 Flush, GDI와 텍스처 생성 포함. |
| timer_lateness_ms | 예정된 Tick 시각 대비 실제 호출 지연. |
| simulation_clamped_ms | 기존 50ms dt 상한 때문에 시뮬레이션에서 제외된 시간. |
| cpu_profile_log_write_ms | JSON 생성·콘솔·파일 출력 비용. 다음 구간에 보고한다. |
| draw_calls | 프레임당 실제 glDrawArrays 호출 수. mean과 max가 프레임 평균·최대이다. |
| submitted_vertices | draw 호출별 정점 수. per_frame은 프레임당 정점 수이며 max는 배치 최댓값이다. |
| buffer_upload_bytes | 동적/캐시 버퍼 업로드별 바이트 수. 텍스처 업로드는 제외한다. |
| texture_switches | 논리적으로 선택한 텍스처가 바뀐 횟수. 실제 draw 수/바인드 수와 다르다. |
| actors_total / actors_visible | 렌더 프레임별 전체/가시 Actor 수. |
| actors_ticked | 실제 Tick 호출 건수. per_frame으로 비교한다. |
| hierarchy_rebuilds / obstacle_rebuilds / navigation_rebuilds | 각각 재생성 발생 건수. |
| navigation_visited_cells | 성공적으로 시작한 거리장 생성 1회당 방문 셀 수. |
| terrain_cache_hits / terrain_cache_misses / terrain_chunks_drawn | 구역별 캐시 재사용/생성/출력 건수. |
| text_cache_hits / text_cache_misses / text_cache_evictions | 문자열 캐시 재사용/미스/교체 건수. |
| gpu_query_skipped | 쿼리 4개가 모두 진행 중이라 새 GPU 측정을 생략한 횟수. |

GPU 결과는 준비된 것만 읽고 대기하지 않는다. 해당 표본이 이전 로그 구간의 프레임에 속할 수 있으므로 CPU와 GPU를 프레임 단위로 직접 대응시키지 않는다.
프레임 시간에는 이벤트 처리·타이머 대기·프로파일러 출력 비용 등도 포함된다. cpu_update_ms + cpu_draw_submit_ms + swap_call_ms를 프레임 시간과 같다고 가정하지 않는다.

## 적용한 개선과 무효화 조건

1. 60Hz 목표 시각 기반 타이머: Update 종료 시점부터 다시 16ms를 기다리던 누적 지연을 제거한다. 처리 시간이 주기를 넘으면 현재 시각으로 재동기화하여 불필요한 한 주기 대기를 피한다. 따라잡기 연속 Update는 만들지 않는다.
2. Scene 계층 목록/작업 버퍼 재사용: 생성·재부착·정리 시 순회 캐시를 무효화한다. Tick 그룹 목록은 프레임 시작 및 Tick 설정/계층 변경 때 재분류한다. 같은 프레임에 생성된 투사체/아이템의 뒤쪽 그룹 갱신과 중복 Tick 방지를 유지한다.
3. 장애물 변경 감지: SetActorLocation/SetRelativeLocation, AttachTo, Destroy, SetBlocksMovement가 충돌 갱신 필요성을 알린다. 부모 이동도 자손 장애물을 반영한다. 이동·부착을 직접 멤버 수정으로 우회하지 않는다.
4. 경로 거리장: 장애물 변경은 즉시 재생성 대상으로 표시한다. 플레이어 타일 변경은 최대 0.3초 간격으로 반영하며 정지 상태의 반복 재생성은 생략한다.
5. 지형: 32×32 타일 구역별 VAO/VBO를 처음 보일 때 생성하고 이후 카메라 오프셋만 셰이더로 전달한다. 화면과 겹치는 구역만 출력한다. 첫 레벨 맵 재생성, 변경된 장애물 구역, 튜토리얼 길 상태 변경에서 캐시를 무효화한다. 앞으로 지형 재질을 변경하는 기능도 해당 구역 캐시를 무효화해야 한다.
6. 텍스처 배칭: 최대 4개 텍스처를 배치에 넣고 정점마다 슬롯을 기록한다. 정점 제출 순서를 유지해 반투명/2.5D 앞뒤 가림을 보존한다. 캐시된 지형도 동일한 정점 레이아웃을 사용한다.
7. 텍스트 캐시: 최대 256개 문자열, 가장 오래 사용하지 않은 항목 하나만 교체한다. 삭제 전에 대기 중인 배치를 제출한다.

지형 캐시는 화면 밖 타일도 구역 단위로 제출하므로 정점 수가 늘 수 있다. draw_calls 단독 감소보다 cpu_draw_submit_ms, gpu_render_ms, frame_ms_p95_approx를 함께 평가한다.
현재 맵은 200×200 고정 크기여서 구역 캐시 개수가 제한된다. 월드가 커질 때는 구역 해제/LRU 정책을 추가해야 한다.

## 비교 절차와 사용자 검증

빌드·실행 확인은 사용자가 수행한다. 실제 FPS 개선 수치는 아직 측정하지 않았다.

1. Release / 같은 해상도 / 디버거 없이 실행한다.
2. 같은 실행·같은 맵에서 정지 10초, 이동 20초, 전투 20초를 기록한다. 무작위 맵이 달라지면 Actor 수/가시 수와 GPU 정보도 함께 비교한다.
3. 첫 구역 진입의 캐시 생성 비용과 재방문의 정상 상태를 분리해 본다.
4. 기본 첫 레벨과 --tutorial 모두 이동·공격·전리품·HUD·반투명 가림·물결/불꽃을 확인한다.
5. N 맵 재생성, 튜토리얼 길 개방/재시작, 창 크기 변경에서 옛 지형이나 어긋난 위치가 남지 않는지 확인한다.
6. 부모 이동, 장애물 이동/삭제, SetBlocksMovement 전환 후 충돌과 몬스터 경로가 따라가는지 확인한다.
7. 이전/이후 JSONL을 함께 제공하면 AI는 session/build/해상도를 먼저 확인하고 프레임 p95·최대, CPU/GPU 시간, 작업량 순으로 비교한다.

## 새 기능 계측

Profiler.h의 ProfileMetric에 식별자를 추가하고 이름 배열과 이 문서에 단위/표본 의미를 기록한다.
기존 키의 의미/단위를 바꾸면 schema_version을 올린다.
ProfileScope로 구간을 감싸고, 대량 반복문 안의 사건은 로컬 카운터로 합산한 뒤 Record로 기록한다.
계측은 현재 GLUT 단일 스레드용이다. 다른 스레드에서 직접 Record를 호출하지 않는다.
프레임/Actor별 콘솔 출력을 추가하지 않는다. 표본은 메모리에 누적해 초당 한 번 출력한다.
