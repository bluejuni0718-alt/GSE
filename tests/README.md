# Scene 공간 검색 회귀 테스트

Visual Studio 2022 C++ 도구(v143)와 Windows SDK가 필요합니다. 게임 실행, OpenGL 컨텍스트, Blender 및 리소스 로딩은 필요하지 않습니다.

개발자 명령 프롬프트에서 프로젝트 루트 기준:

```bat
MSBuild tests\SceneSpatialTests.vcxproj /p:Configuration=Debug /p:Platform=x64
"%LOCALAPPDATA%\SimpleGame\Tests\SceneSpatial\bin\SceneSpatialTests.exe"
```

출력 및 중간 파일은 LOCALAPPDATA에 저장합니다. 필요하면 OutDir/IntDir를 명령행에서 각각 지정할 수 있습니다. 성공 시 PASS, 실패 시 원인과 종료 코드 1을 반환합니다. 실제 렌더링 품질과 FPS를 검증하는 테스트는 아닙니다.
