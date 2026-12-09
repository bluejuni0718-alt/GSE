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

- event = performance_window, schema_version = 2 (비동기 모니터링 적용 이후).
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
| terrain_cache_hits / terrain_cache_misses / terrain_chunks_drawn | 화면에 그리는 구역의 캐시 재사용/생성/출력 건수. |
| terrain_chunks_prewarmed / cpu_terrain_prewarm_ms | 화면 밖에서 미리 생성한 구역 수 / 생성과 업로드 시간(ms). |
| terrain_texture_binds | 지형 패스의 실제 텍스처 바인딩 호출 수. |
| stream_buffer_storage_resets | 동적 정점 버퍼의 스토리지 할당·교체 호출 수. |
| text_cache_hits / text_cache_misses / text_cache_evictions | 문자열 캐시 재사용/미스/교체 건수. |
| gpu_query_skipped | 쿼리 4개가 모두 진행 중이라 새 GPU 측정을 생략한 횟수. |

GPU 결과는 준비된 것만 읽고 대기하지 않는다. 해당 표본이 이전 로그 구간의 프레임에 속할 수 있으므로 CPU와 GPU를 프레임 단위로 직접 대응시키지 않는다.
프레임 시간에는 이벤트 처리·타이머 대기·프로파일러 출력 비용 등도 포함된다. cpu_update_ms + cpu_draw_submit_ms + swap_call_ms를 프레임 시간과 같다고 가정하지 않는다.

## 적용한 개선과 무효화 조건

1. 60Hz 목표 시각 기반 타이머: Update 종료 시점부터 다시 16ms를 기다리던 누적 지연을 제거한다. 처리 시간이 주기를 넘으면 현재 시각으로 재동기화하여 불필요한 한 주기 대기를 피한다. 따라잡기 연속 Update는 만들지 않는다.
2. Scene 계층 목록/작업 버퍼 재사용: 생성·재부착·정리 시 순회 캐시를 무효화한다. Tick 그룹 목록은 프레임 시작 및 Tick 설정/계층 변경 때 재분류한다. 같은 프레임에 생성된 투사체/아이템의 뒤쪽 그룹 갱신과 중복 Tick 방지를 유지한다.
3. 장애물 변경 감지: SetActorLocation/SetRelativeLocation, AttachTo, Destroy, SetBlocksMovement가 충돌 갱신 필요성을 알린다. 부모 이동도 자손 장애물을 반영한다. 이동·부착을 직접 멤버 수정으로 우회하지 않는다.
4. 경로 거리장: 장애물 변경은 즉시 재생성 대상으로 표시한다. 플레이어 타일 변경은 최대 0.3초 간격으로 반영하며 정지 상태의 반복 재생성은 생략한다.
5. 지형: 32×32 타일 구역별 VAO/VBO를 생성해 재사용한다. 가시 구역은 즉시 준비하고, 가시 캐시 미스가 없는 프레임에 화면 바깥 192px 범위의 구역을 최대 하나 미리 준비한다. 화면과 겹치는 구역만 출력하며 연속 지형 배치의 셰이더와 텍스처 상태를 재사용한다. 첫 레벨 맵 재생성, 변경된 장애물 구역, 튜토리얼 길 상태 변경에서 캐시를 무효화한다. 앞으로 지형 재질을 변경하는 기능도 해당 구역 캐시를 무효화해야 한다.
6. 텍스처 배칭: 최대 4개 텍스처를 배치에 넣고 정점마다 슬롯을 기록한다. 정점 제출 순서를 유지해 반투명/2.5D 앞뒤 가림을 보존한다. 캐시된 지형도 동일한 정점 레이아웃을 사용한다.
7. 텍스트 캐시: 최대 256개 문자열, 가장 오래 사용하지 않은 항목 하나만 교체한다. 삭제 전에 대기 중인 배치를 제출한다.

지형 캐시는 화면 밖 타일도 구역 단위로 제출하므로 정점 수가 늘 수 있다. draw_calls 단독 감소보다 cpu_draw_submit_ms, gpu_render_ms, frame_ms_p95_approx를 함께 평가한다.
튜토리얼은 200×200, 마을 테스트는 400×400 고정 크기다. 마을의 지형 캐시는 최대 169구역이며 구역 해제/LRU는 아직 없다. 넓은 지역을 순회할 때 GPU 메모리 사용도 확인해야 한다.

## 비교 절차와 사용자 검증

빌드·실행 확인은 사용자가 수행한다. 실제 FPS 개선 수치는 아직 측정하지 않았다.

1. Release / 같은 해상도 / 디버거 없이 실행한다.
2. 같은 실행·같은 맵에서 정지 10초, 이동 20초, 전투 20초를 기록한다. 무작위 맵이 달라지면 Actor 수/가시 수와 GPU 정보도 함께 비교한다.
3. 첫 구역 진입의 캐시 생성 비용과 재방문의 정상 상태를 분리해 본다.
4. 기본 마을 테스트, --hunting 첫 레벨과 --tutorial에서 해당 모드의 이동·공격·보상·HUD·반투명 가림·물결/불꽃을 확인한다.
5. N 맵 재생성, 튜토리얼 길 개방/재시작, 창 크기 변경에서 옛 지형이나 어긋난 위치가 남지 않는지 확인한다.
6. 부모 이동, 장애물 이동/삭제, SetBlocksMovement 전환 후 충돌과 몬스터 경로가 따라가는지 확인한다.
7. 이전/이후 JSONL을 함께 제공하면 AI는 session/build/해상도를 먼저 확인하고 프레임 p95·최대, CPU/GPU 시간, 작업량 순으로 비교한다.

## 새 기능 계측

### 간단한 NPC 간 교류

| 고정 키 | 단위·표본 |
|---|---|
| cpu_npc_interaction_ms | ms / 마을 Update의 교류 조정 1회. NPC Tick 이후 짝 선택·시간·종료 처리 |
| npc_interactions_started | count / 한 쌍의 교류 시작 1회 |
| npc_interactions_completed | count / 한 쌍의 정상 완료 1회 |
| npc_interactions_cancelled | count / 한 쌍의 위험·대화·삭제·비활성·시간 초과 취소 1회 |
| npc_interaction_pairs | count / 교류 조정 종료 시 진행 중인 쌍 수. 접근 단계 포함 |

cpu_npc_interaction_ms는 cpu_update_ms에 포함되며 cpu_actor_tick_ms와는 별도 구간이다.
접근 이동과 위험 반응은 기존 cpu_npc_ai_ms에 포함된다. 이벤트 수는 sum, 현재 쌍 수는 mean/max로 비교한다.
기존 콘솔 요약과 JSONL의 초당 1회 출력은 유지한다.

### 브라우저 모니터 스냅샷

`docs/MONITORING.md`의 JSON 내보내기는 마을 테스트·튜토리얼 Draw에서 최대 초당 1회 발생한다.

| 고정 키 | 단위·표본 |
|---|---|
| cpu_monitor_snapshot_ms | 구버전 동기 저장 지표. 스키마 2에서는 키만 유지하며 samples=0이다. |
| cpu_monitor_capture_ms | ms / 메인 스레드의 상태 복사·작업 제출 1회. cpu_draw_submit_ms에 포함된다. |
| monitor_worker_elapsed_ms | ms / 작업 스레드의 JSON 생성·파일 기록·교체·최초 브라우저 실행 경과 시간. 대기를 포함하며 CPU 사용 시간은 아니다. |
| monitor_publish_skipped | count / 이전 작업이 진행 중이라 상태 복사를 건너뛴 1초 주기 |
| monitor_snapshot_bytes | byte / 성공적으로 교체한 JSON 스냅샷 |
| monitor_write_failures | count / 환경 경로·파일 기록·교체 실패 1회당 1 |

cpu_monitor_capture_ms는 cpu_draw_submit_ms 안에 포함되므로 더하지 않는다. monitor_worker_elapsed_ms는 별도 스레드의 경과 시간이므로 CPU/GPU 프레임 시간에 합산하지 않는다. 완료 결과는 다음 1초 주기 또는 종료 시 메인 스레드에서 기록되어, 상태 복사와 다른 로그 구간에 속할 수 있다.
스냅샷당 비용은 mean/max, 프레임당 비용은 per_frame을 사용한다. 파일 쓰기 비용은 실행 후 사용자 로그로 확인해야 한다.
기존 콘솔 요약과 성능 JSONL은 초당 1회 형식을 유지한다. JSON 상태 파일은 상세 성능 JSONL과 별개다.

### 마을 테스트 NPC 지표

scene은 `village_test`다. 콘솔은 기존 초당 1회 FPS·draw call 평균/최대를 유지하며 아래 지표는 JSONL에만 추가한다. 기존 키의 의미는 변경하지 않았다.

| 고정 키 | 단위·표본 |
|---|---|
| cpu_npc_ai_ms | ms / 생존 NPC의 UpdateResident 호출 1회. 이동·위험 감지·경로 요청 포함 |
| cpu_npc_path_ms | ms / 경로 재탐색 요청 1회. 직선 경로 판정 및 제한된 로컬 격자 탐색 포함 |
| npc_updates | count / 실행한 NPC 갱신 1회마다 1 |
| npc_repaths | count / 경로 재탐색 요청 1회마다 1. 실패한 요청도 포함 |
| village_residents_alive | count / Draw 호출 1회에 생존 고유 NPC 수. 시작 26, 고유 적대 NPC 포함 |
| village_enemies_alive | count / Draw 호출 1회에 생존 일반 적 수. 시작 52, 의뢰 요괴 4마리 포함, 고유 NPC 제외 |

시간 지표는 호출 단위 평균·최대다. 프레임 비용 비교에는 sum / frames를 사용한다.
생존 수는 mean·max를 사용하고 sum을 총 생성 수로 해석하지 않는다. npc_updates/npc_repaths의 sum은 해당 출력 구간의 실행 횟수다.
cpu_npc_path_ms는 cpu_npc_ai_ms 안에, cpu_npc_ai_ms는 cpu_actor_tick_ms 및 cpu_update_ms 안에 포함되므로 합산하지 않는다.
대화·정지 중에는 AI 호출이 없지만 생존 수는 화면 출력 시 계속 기록한다.
원거리 NPC의 위협 감지는 1초, 가까운 NPC는 0.3초 간격이다. 이동 자체는 기존 Tick에서 진행한다.
경로는 목표 변경·경로 소진에 따라 재탐색하며 실패 시 2초 후 재시도한다. 이동이 막히면 경로를 비우고 다시 찾는다.
현재 건물은 고정이다. 향후 건물을 동적으로 이동·생성·삭제하는 기능을 추가할 때는 NPC 경로도 장애물 변경에 맞춰 무효화해야 한다.

Profiler.h의 ProfileMetric에 식별자를 추가하고 이름 배열과 이 문서에 단위/표본 의미를 기록한다.
기존 키의 의미/단위를 바꾸면 schema_version을 올린다.
ProfileScope로 구간을 감싸고, 대량 반복문 안의 사건은 로컬 카운터로 합산한 뒤 Record로 기록한다.
계측은 현재 GLUT 단일 스레드용이다. 다른 스레드에서 직접 Record를 호출하지 않는다.
프레임/Actor별 콘솔 출력을 추가하지 않는다. 표본은 메모리에 누적해 초당 한 번 출력한다.

## 블렌더 애니메이션 지표

- animation_sprites_drawn: AnimatedModel로 제출한 스프라이트 수. per_frame을 비교한다.
- animation_fallbacks: 요청한 ID의 애니메이션을 찾지 못한 호출 수. 정상 배포에서 0이어야 하며, 파일 누락 시 기존 정지/도형 출력으로 복귀한다.
- animation_resident_texture_bytes: 프레임당 한 번 기록한 애니메이션 텍스처 기본 레벨 바이트 수. 현재 전체 로딩 시 160432128. mean/max를 사용하며 sum/per_frame은 메모리 증가량이 아니다. 드라이버 오버헤드·기존 텍스처·프레임버퍼는 포함하지 않는다.

애니메이션 지표의 의미와 콘솔/JSONL 초당 1회 주기는 유지한다. 비동기 모니터링 도입 이후 성능 JSONL은 schema_version=2를 사용한다.
동일 장면에서 texture_switches, draw_calls, cpu_draw_submit_ms, gpu_render_ms를 비교한다. 페이지 전환으로 draw call이 증가할 수 있으며 실제 FPS 영향은 게임 실행으로 확인해야 한다.

## 비동기 모니터링 검증

- 한 번에 한 작업만 실행한다. 저장이 지연되면 대기열 없이 이번 전송을 생략하고 다음 주기에 최신 상태를 복사한다.
- 작업 스레드는 복사된 문자열·수치·좌표만 사용한다. Actor, Scene, OpenGL 및 Profiler에는 접근하지 않는다.
- 종료 시 마지막 작업을 회수한 뒤 Actor를 정리한다. 파일 시스템이나 브라우저 실행이 지연되면 종료 대기 시간은 길어질 수 있다.
- N 초기화 중에도 이미 복사된 스냅샷은 유효하며, 다음 제출에 초기화된 상태가 반영된다. 캡처 시각은 updated_at_unix_ms로 확인한다.
- 동일 조건에서 cpu_monitor_capture_ms와 프레임 p95/최대 시간을 이전 로그와 비교한다. 작업 시간만으로 FPS 개선을 판단하지 않는다.
- 저장 실패 시 기존 state.json을 유지하며 monitor_write_failures를 증가시키고 다음 주기에 재시도한다.

## Actor 구역별 렌더 후보 검색

- Scene은 16×16 월드 단위 구역에 Actor 위치를 인덱싱한다. 카메라/창 크기와 최대 cullMargin으로 확장한 화면 사각형을 역투영해 후보 구역을 구한다. 최종 화면 판정과 layer → x+y → 씬 그래프 순서 정렬은 기존 결과를 유지한다.
- DrawActors의 project/unproject는 지면 좌표의 서로 역인 아핀 변환이어야 한다. 새로운 카메라/줌 구현 시 두 변환을 함께 바꾼다.
- 이동·상대 위치 변경은 해당 Actor와 모든 자손을 dirty 처리한다. 부착/분리·생성·삭제 및 렌더 레이어/여백/항상 표시 변경도 갱신한다. 숨김·활성 상태는 후보의 최종 판정에서 읽으며 숨겨진 Actor도 인덱스에 유지한다.
- Actor::SetRenderLayer, SetCullMargin, SetAlwaysVisible을 사용한다. 레이어·여백·항상 표시 필드의 직접 수정은 허용하지 않는다. Terrain의 alwaysVisible과 Screen/Hud는 별도 목록으로 항상 후보에 포함한다.
- 같은 구역 안의 이동은 좌표만 갱신하고 구역 컨테이너는 재생성하지 않는다. 동일 깊이의 동률은 계층 순서로 풀어 기존 stable_sort의 가림 순서를 보존한다.

| 지표 | 단위·표본 |
|---|---|
| cpu_render_spatial_sync_ms | ms / 변경된 인덱스 동기화 1회. cpu_cull_sort_ms에 포함되므로 합산하지 않는다. |
| render_spatial_actor_updates | count / 동기화 1회에 처리한 변경 Actor 수 |
| render_spatial_cells_queried | count / 프레임당 후보를 읽은 점유 구역 수 |
| render_candidate_actors | count / 프레임당 가시성 검사 후보 수. 항상 표시 객체 포함 |

기존 actors_total / actors_visible와 새 render_candidate_actors의 mean/per_frame을 함께 비교한다. 후보 감소만으로 FPS 개선을 단정하지 않는다. 프레임 시간과 cpu_cull_sort_ms도 같은 장면에서 비교한다. 기존 로그 키의 의미와 성능 스키마 2, 콘솔/JSONL 초당 1회 출력은 유지한다.

회귀 테스트는 tests/SceneSpatialTests.vcxproj에서 실제 Actor.cpp·Scene.cpp를 연결하며 OpenGL 창 없이 실행한다. 기존 전체 순회/안정 정렬과 가시 목록 및 순서를 비교하고, 부모 이동·다단계 부착/분리·숨김·활성·레이어·여백·삭제·재생성·카메라 이동·해상도 변경을 검증한다. 2,500개 원거리 Actor가 있는 경우 불필요한 투영이 줄었는지도 검사한다. 실제 게임 빌드와 시각 검증은 별도다.
