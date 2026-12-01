# Actor 기반 씬 구성

첫 레벨과 튜토리얼 모두 `Scene → Actor` 구조를 사용합니다. 액터 목록과 수명 관리는 기존 Scene이 직접 담당합니다.
ActorList는 Scene.h에 정의된 타입별 참조 목록이며 별도의 월드나 관리 계층이 아닙니다.
언리얼의 SpawnActor, BeginPlay, Tick, EndPlay, Destroy 개념을 참고한 현재 프로젝트용 구현입니다.

## 역할

| 구성 | 담당 |
|---|---|
| Actor | 고유 ID, 이름, 위치, 표시·갱신 활성화, 렌더링 레이어, 수명 주기 |
| ActorList<T> | 씬에 생성한 특정 타입의 액터를 참조하는 목록 |
| Scene | 입력·게임 규칙, 액터 생성·보관·Tick·컬링·깊이 정렬·삭제 정리 |
| Renderer | 캐시된 모델·텍스처와 도형을 OpenGL로 출력 |

몬스터·투사체·전리품·주민·동물·환경물은 Actor를 상속합니다. 플레이어·집·등불·장승·지형·HUD·안개처럼 별도 데이터 타입이 필요 없는 대상은 Actor 인스턴스로 등록합니다.
기존 씬의 개별 갱신·그리기 함수를 액터 훅에 연결했습니다. 새 전용 클래스에서는 가상 함수를 직접 재정의할 수 있습니다.
경험치·퀘스트·전투 수치 등 게임 규칙은 기존 씬에 남아 있으며, 이번 변경은 오브젝트 제어 구조를 바꿉니다.

## 위치와 렌더링

- 월드 위치는 `GetActorLocation()` / `SetActorLocation(Point)`, 부모 기준 상대 위치는 `GetRelativeLocation()` / `SetRelativeLocation(Point)`으로 제어합니다. 위치 데이터에 직접 접근하지 않습니다.
- 플레이어와 장승은 `PlayerLocation()` / `ShrineLocation()`으로 현재 월드 위치를 조회합니다. 이동은 충돌 계산 후 `SetActorLocation()`으로 반영합니다.
- `SetActorHidden(true)`는 해당 액터의 본체·그림자·부속 효과를 함께 숨깁니다. 숨김과 Tick 중단은 별개입니다.
- `SetActorTickEnabled(false)`로 갱신을 중단할 수 있습니다. 정적 액터의 Tick은 기본적으로 꺼져 있습니다.
- 출력 순서는 지형, 바닥 효과, 월드 오브젝트, 투사체, 공격 효과, 화면 효과, HUD입니다. 씬 오브젝트는 `x + y`로 정렬합니다.
- 나무의 줄기·잎, 건물의 벽·지붕, 캐릭터의 그림자·공격 궤적은 소유 액터의 구성 도형입니다.
- 지형은 고정 월드 격자 전체를 담당하는 액터입니다. 타일마다 별도 액터를 만들지 않으며, 기존 카메라 범위 제한 렌더링을 유지합니다. 지형 및 화면 전체 HUD의 기준 좌표를 바꾸는 것은 별도 레이아웃/지형 작업입니다.
- 첫 레벨의 장애물 격자는 환경 액터의 위치·삭제 상태와 동기화됩니다. 기존 튜토리얼의 건물 충돌도 집 액터 위치를 사용합니다.
- 모델 캐시와 불꽃·물결 셰이더는 기존 Renderer 경로를 유지합니다.

## 수명 주기와 참조

1. `SpawnActor<T>(...)`가 액터를 만들고 씬에 등록합니다. 액터 주소는 배열 확장 중에도 유지됩니다.
2. 씬 초기화 또는 다음 Tick에서 `BeginPlay()`가 한 번 호출됩니다. Draw에서는 수명 주기를 갱신하지 않습니다.
3. 플레이어 → 동물 → 적 → 투사체 → 전리품 순서로 Tick합니다. 이전 그룹에서 생성한 투사체는 같은 프레임의 이후 그룹에서 갱신할 수 있습니다. 액터당 Tick은 프레임당 최대 한 번입니다.
4. `Destroy()` 이후 해당 액터는 Tick과 렌더링에서 즉시 제외됩니다.
5. 안전한 정리 시점에 `EndPlay()`가 한 번 호출되고 씬에서 제거됩니다. 아직 BeginPlay하지 않은 액터에는 EndPlay를 호출하지 않습니다.
6. ActorList의 `RemoveDestroyed()`가 보유 참조를 해제합니다. 외부에서 shared_ptr를 보유하면 메모리는 그 참조가 해제될 때까지 유지되지만, 액터는 비활성 상태입니다.
7. 씬 소멸자는 멤버가 사라지기 전에 액터를 정리합니다. 종료된 씬의 SpawnActor는 빈 포인터를 반환합니다. 종료 훅에서 새 액터를 생성하지 않습니다.

자기 자신을 콜백에서 shared_ptr로 캡처하면 순환 참조가 생깁니다. 자신의 포인터 또는 weak_ptr를 사용합니다.
`GetActors()`는 안전하게 순회할 수 있는 참조 목록 사본을 돌려줍니다. `GetActorId()`는 해당 씬에서 재사용하지 않는 식별자입니다.
씬에서 제거된 액터의 `GetScene()`는 nullptr입니다. 액터를 다른 씬에 값 복사하거나 직접 delete하지 않습니다.
튜토리얼 주민은 대화 역할의 인덱스를 유지하기 위해 삭제 후에도 비활성 참조를 보관하고, 대화·접근 대상에서는 제외합니다.

## 씬 그래프

별도 관리 계층 없이 Scene이 Actor의 부모·자식 관계를 순회합니다. 환경(Environment), 캐릭터(Characters), 효과(Effects), UI(Interface)를 그룹 액터로 구성합니다. 첫 레벨은 전리품(Items)과 환경 아래 야영지(Camp)도 사용합니다. 고정 격자 지형은 독립 루트입니다.

- `child->AttachTo(parent)`는 월드 위치를 유지하며 부모를 바꿉니다.
- `AttachmentRule::KeepRelative`를 지정하면 기존 상대 위치를 유지합니다.
- `DetachFromParent()`는 기본적으로 월드 위치를 유지하며 루트로 분리합니다.
- 부모의 위치 변경은 자식의 월드 위치에 즉시 반영됩니다. 현재 변환은 2D 평행 이동이며 회전·스케일 상속은 포함하지 않습니다.
- 부모의 숨김은 자식에도 적용됩니다. `SetActorActive(false)`는 하위 트리의 Tick과 출력을 중단합니다. `SetActorTickEnabled(false)`는 해당 액터 자신의 Tick만 중단합니다.
- 부모 `Destroy()`는 자손도 삭제합니다. 보존할 자식은 먼저 분리합니다.
- 자기 자신·자손 아래로의 부착, 다른 Scene의 부모, 삭제 대기 중인 액터 부착은 거부하고 false를 반환합니다.
- `GetParent()` / `GetChildren()`으로 관계를 확인합니다. 부모·자식 연결은 weak_ptr이며 실제 보관은 Scene이 담당합니다.
- `GetRootActors()` / `GetActorsInHierarchy()`는 루트 목록과 부모 우선 깊이 순회 목록을 제공합니다. 삭제 대기 중인 액터는 실제 정리 전까지 목록에 포함될 수 있습니다.
- 같은 Tick 그룹 안에서는 부모가 먼저 갱신됩니다. 렌더링은 계층을 순회해 월드 위치를 얻은 뒤 기존 레이어와 깊이 순서로 정렬합니다. 부모가 화면 밖이어도 자식은 별도로 컬링합니다.
- 지형·HUD 레이아웃과 적의 귀환 지점 등 게임 규칙 좌표는 액터 위치 상속과 별개입니다.

```cpp
auto group = SpawnActor<Actor>(Point(100, 100), "Props");
auto child = SpawnActor<Actor>(Point(102, 101), "Lantern");
child->AttachTo(group); // 상대 위치 (2, 1), 월드 위치 유지
group->SetActorLocation(Point(110, 100)); // 자식 월드 위치 (112, 101)
child->DetachFromParent(); // (112, 101)을 유지하며 루트가 됨
```

확인 항목: 부모 이동·숨김·활성화, KeepWorld/KeepRelative 재부착, 순환 연결 거부, 부모 삭제와 자식 정리, 맵 재생성 후 이전 액터 잔존 여부. 빌드·실행 검증은 사용자 확인 대상으로 남아 있습니다.

## 새 액터 추가 예시

Tick 그룹은 `SetTickGroup`, 충돌 여부는 `SetBlocksMovement`로 변경합니다.
직접 필드를 수정하면 갱신 캐시를 무효화할 수 없으므로 해당 필드는 비공개입니다.
씬 순회·장애물·렌더링 캐시의 무효화 조건과 계측 방법은 `PROFILING.md`를 따릅니다.

LevelOne 내부에서 간단한 등불을 추가할 수 있습니다.

```cpp
auto lantern = SpawnActor<Actor>(Point(104, 102), "ExtraLantern");
std::weak_ptr<Actor> handle = lantern;

lantern->SetDrawFunction([this, handle](Renderer& renderer)
{
    if (auto actor = handle.lock())
    {
        renderer.Scenery(Project(actor->GetActorLocation()), 3);
    }
});

// 이후 제어 예시
lantern->SetActorLocation(Point(105, 102));
lantern->SetActorHidden(true);
lantern->Destroy();
```

전투 상태나 고유 동작이 늘어나면 Actor 파생 클래스에 데이터를 두고 `Tick` / `Draw`를 재정의합니다.
입력 키와 기존 전투·퀘스트·경험치 규칙을 수정할 필요는 없습니다.

## 사용자 확인 항목

빌드·실행·화면 검증은 수행하지 않았습니다.

- 기본 첫 레벨: 이동, 근접/부적 공격, 요괴 재등장, 전리품 획득, 경험치 상승.
- N으로 반복 재생성: 이전 액터가 남거나 보상이 중복되지 않는지 확인.
- 튜토리얼(--tutorial): NPC 대화, 동물 이동, 네 요괴 처치, 장승 복구, 재시작.
- 나무·건물·아이템·캐릭터의 앞뒤 가림과 바닥 공격 예고, HUD 표시.
- 일시정지·대화·능력치 창에서 액터 갱신 정지 및 재개.
- 추가한 액터의 위치 변경·숨김·Tick 중단·Destroy 적용, 종료 시 정상 정리.

## 렌더 구역 인덱스

Scene은 16×16 월드 구역으로 렌더 후보를 관리합니다. 렌더 설정은 SetRenderLayer / SetCullMargin(픽셀) / SetAlwaysVisible로 변경하며, 조회는 GetRenderLayer / GetCullMargin / IsAlwaysVisible을 사용합니다. 필드를 직접 수정하지 않습니다.
위치·상대 위치·부착·분리 변경은 자손의 공간 인덱스까지 무효화합니다. 숨김/활성은 최종 가시성 판정에서 적용되며, 삭제 시 인덱스에서 제거합니다. 같은 깊이의 가림 순서는 씬 그래프 순서를 따릅니다.
카메라 변환을 바꿀 경우 DrawActors에 전달하는 투영과 역투영을 함께 갱신해야 합니다. 게임 화면과 FPS 검증은 별도이며, 공간 검색 회귀 검증 방법은 tests/README.md에 있습니다.
