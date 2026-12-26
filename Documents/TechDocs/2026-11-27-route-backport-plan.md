# 항로 기능 역이식 계획: opens100-web → OpenS100 (2026-11-27)

- 상태: 계획만 작성. 미착수.
- 지침: 1(라이브러리), 5(opens100-web 역이식, 개념 모델·모듈 경계 맞춤), 18(전 플랫폼), 22(SOLID), 25(현대적 C++).
- 기준: opens100-web `b134c7b`(bluemap-github 체크아웃), OpenS100 `3c9a9248`(`dev-jogm`).
- 웹 쪽 계획 문서: `docs/plans/route-monitoring-plan.md`(1~3단계 완료), `docs/plans/route-edit-core-plan.md`(미착수).

## 1. 지금 상태

### 1.1 OpenS100: 항로 기능이 없다

| 있는 것 | 위치 | 항로에 쓰이는 곳 |
|---|---|---|
| S-421 FC 1.0.0, S-421 PC(XSLT: `RouteWaypoint`, `RouteWaypointLeg`, `RouteActionPoint`, 선 스타일 `RTEACT*`/`RTEALT*`) | `ProgramData/FC/S-421_FC.xml`, `ProgramData/PC/S421_Portrayal` | S-421 GML을 데이터셋으로 열어 **보는 것**만 된다 |
| 항정선·측지선 정·역 문제(미터, GeographicLib) | `LatLonUtility/Geodesy.h` (`s100::geodesy`) | 구간 코스·거리 |
| 경보 카탈로그 파서, 인스트럭션의 `AlertReference` 보존 | `PortrayalCatalogue/AlertCatalog.*`, `GISLibrary/SENC_AlertReference.h`, `DisplayListJson` | 항로 검사의 재료. **탐지(영역과 만나는지)는 없다** |
| 그리기 추상 | `GISLibrary/IRenderer.h`, `ViewFrame.h` | 항로 그리기 |
| GML 읽기 | `GISLibrary/S10XGML` | S-421 읽기 |

없는 것: 항로 모델, 변침점 편집, 스케줄, 선회 호, XTD 회랑, 항로 검사, 항로 감시(XTE·경보), 자선·오토파일럿, S-421/RTZ 읽기·쓰기(모델로), 항로 그리기·편집 UI. 뷰어의 `beModifyWaypoint`/`modifyWaypointIndex`(`OpenS100/OpenS100View.h:68`)는 쓰이지 않는 흔적이다.

### 1.2 opens100-web: 계획 → 검사 → 감시가 돈다

| 묶음 | 파일 (`packages/core/src/`) | 줄 | 내용 |
|---|---|---|---|
| 모델·편집 | `route/route.ts`, `s421-model.ts`, `rtz-model.ts`, `action-point.ts` | 734 | S-421(IEC 63173-1) 속성명 그대로의 Route/Waypoint/ActionPoint, `validateRoute`, append/insert/delete/reverse, `routeLegs`, `recalculateSchedule` |
| 기하 | `route/turn.ts`, `corridor.ts`, `vector.ts`, `planar.ts` | 450 | 선회 호, XTL 회랑(오프셋 선 + 교차 트림 + 커넥터 + 바깥쪽 호), 구간별 닫힌 링, `crossTrackDistance` |
| 검사 | `route/route-check.ts`, `look-ahead.ts`의 `detectAlerts`, `alert-catalogue.ts` | 89 + 365 | 구간 회랑 링을 `routePlan` 모드로 경보 탐지, `routeWaypointLegIssue` 요약 |
| 감시 | `route/route-tracker.ts`, `route-monitor.ts` | 271 | WOP 기반 목표 WP 전환, XTE·DTW·BTW·TTG·ETA, `offTrack`/`waypointApproach`/`endOfRoute` |
| 시뮬레이션 | `own-ship.ts`, `autopilot.ts`, `own-ship-fix.ts`, `route/track-pilot.ts` | 728 | Nomoto 1차 자선, 캐스케이드 오토파일럿, Track 모드 |
| 그리기·편집 | `packages/openlayers/src/route-layer.ts`, `route-editor.ts` | 748 | OpenLayers에 묶여 있다. core로 내리는 계획(`route-scene`/`route-style`/`route-hit-test`/`route-edit`)은 미착수 |
| 앱 | `apps/viewer-ol/src/route.ts` | 432 | Route 카드, localStorage |
| 테스트 | `packages/core/test/route*.test.ts` 6개 | 593 | 이식 정확성의 기준 |

웹에도 **아직 없는 것**: S-421/RTZ 읽기·쓰기(원천 `web-ecdis/frontend/src/domain/route/{S421Converter,S421V1Parser,S421V1Writer,RtzConverter}.ts`와 테스트가 로컬에 있다), 기록·재생, 센서 공급원, 액션 포인트 편집.

다른 원천: KHOA 뷰어 `S-100SimpleEditor/RoutePlanner`(C++/MFC, RTZ 리더가 pugixml판까지 있다). 모델은 웹 것을 따르고, RTZ 읽기를 옮길 때만 대조한다.

## 2. 결론

1. 웹 `core/src/route`를 **새 모듈 `opens100::route`(폴더 `Route/`, 네임스페이스 `s100::route`)** 로 1:1 이식한다. 파일 이름과 함수 경계를 웹과 맞춘다(지침 5). `latlon`에만 의존하고 MFC·Windows·렌더러를 모른다.
2. 경보 탐지(`detectAlerts`)가 먼저 있어야 항로 검사가 된다. 이것은 항로와 별개로 전방 감시에도 쓰이므로 **`s100::alert`로 따로 이식**하고, 항로 모듈은 인터페이스(`IAlertDetector`)로만 본다(의존성 역전).
3. 그리기·편집은 웹의 OL 코드를 옮기지 않는다. 웹이 계획만 세운 **scene/style/hit-test/edit-session을 C++에서 먼저 만든다.** 어댑터는 `IRenderer`(그리기)와 뷰어의 마우스 핸들러(입력) 둘이다. 웹이 나중에 같은 모양으로 내리면 두 저장소가 맞는다.
4. S-421/RTZ는 web-ecdis의 변환기와 테스트를 옮긴다. 웹보다 OpenS100이 먼저 갖게 된다.
5. 단위는 웹과 같게 둔다: 모델 내부 NM·kn, XTE와 S-421은 m. `s100::geodesy`(미터)와의 환산은 모듈 경계 한 곳에서 한다. 테스트 수치를 그대로 옮기기 위해서다.

## 3. 설계

### 3.1 모듈과 의존

```
latlon (Geodesy, +Planar)  ←  route (모델·기하·tracker·monitor·ownship·scene·edit)
portrayal (디스플레이 리스트) ←  alert (DetectAlerts, look-ahead 영역)   — IAlertDetector 구현
dataset (pugixml)           ←  route-io (S-421 2.0/1.0, RTZ 읽기·쓰기)
view                         ←  RouteLayer (RouteScene → IRenderer)
OpenS100 (MFC)               ←  항로 패널, 마우스 → RouteEditSession
```

### 3.2 TypeScript → C++ 대응

| 웹 | C++ |
|---|---|
| `Waypoint` 판별 합집합(start/intermediate/end) | `struct Waypoint { WaypointType type; … std::optional<LegParams> leg; std::optional<double> radius; }`. 종류와 필드의 일치는 `ValidateRoute`가 지킨다 |
| `Route = Waypoint[]`, 불변 편집 함수 | `using Route = std::vector<Waypoint>`; `[[nodiscard]] Route AppendWaypoint(const Route&, Position, const RouteDefaults&)` 등 값 반환 |
| `Date` | `std::chrono::sys_time<std::chrono::milliseconds>` |
| 선택 필드 | `std::optional` |
| `throw new Error` (잘못된 색인) | `std::optional`/`Result` 반환. 예외는 쓰지 않는다(지침 25c) |
| `RouteIssue.path: (string\|number)[]` | `std::vector<std::variant<std::string, std::size_t>>` |
| `crypto.randomUUID()` | 호스트가 주는 id 생성기, 기본은 `<random>` UUID v4 |
| `mercatorAbout`, `inRing`, `segmentsMeet` | `LatLonUtility/Planar.h` (등장위도는 GeographicLib) |
| `WeakMap` 회랑 캐시 | `RouteMonitor` 객체가 회랑을 멤버로 든다 |
| `onChange` 콜백 | `std::function` |

### 3.3 그리기와 편집

- `RouteScene BuildRouteScene(route, actionPoints, check)`: 그리는 순서대로의 항목(`waypoint`, `leg`, `turn`, `limit`, `action-point`, `action-radius`, `leg-label`, `highlight`)과 지리 좌표. 웹 `route-layer.ts`의 `redraw()` 본문이 원천이다.
- `RouteStyle`: 색 토큰(`PLRTE`, `APLRT`, `CHGRD`, `CHBLK`, `DNGHL`, `CHYLW`)과 굵기·점선·반지름. 색은 S-101 PC의 색 프로파일에서 찾고 없으면 대체 색.
- `RouteLayer`(`view`): 장면을 `Scaler`로 화면 좌표로 옮겨 `IRenderer::StrokePath`/`FillPath`/`FillText`로 그린다. 차트 위, 자선 아래.
- `HitTestRoute(scene, pixel, project, tolerance)`와 `RouteEditSession`(append/edit 모드, click/doubleClick/dragStart·Move·End/contextMenu/key): 화면 픽셀과 지리 좌표만 다룬다. 뷰어는 `OnLButtonDown` 등에서 이것을 부르고, `dragStart`가 `true`일 때만 지도 이동을 막는다.
- 파일로 연 S-421 GML은 지금처럼 PC(XSLT)로도 그려진다. "항로로 가져오기"를 하면 모델이 되어 `RouteLayer`가 그린다. 편집 중인 항로를 PC로 그리는 것(모델 → S-421 피처 → XSLT)은 이번 범위 밖이다(6절 결정 2).

## 4. 단계

각 단계는 따로 커밋하고, 끝날 때 Windows 솔루션 테스트와 CMake(Linux) 빌드가 통과해야 한다.

| 단계 | 내용 | 원천 | 산출물 | 검증 | 크기 |
|---|---|---|---|---|---|
| **RT-0** | 평면 기하. `Planar.h`: `MercatorAbout`, `InRing`, `SegmentsMeet`, `SegmentIntersection`, 벡터, `PlanarLength` | `planar.ts`, `route/vector.ts` | `LatLonUtility/Planar.*` | `PlanarTest.cpp`: 날짜변경선 왕복, 위도별 길이 | S |
| **RT-1** | 모델·검증·편집·스케줄. CMake 타깃 `opens100::route`, vcxproj | `route.ts`, `s421-model.ts`, `rtz-model.ts`, `action-point.ts` | `Route/Route.*`, `S421Model.h`, `RtzModel.h`, `ActionPoint.*` | `route.test.ts`(174줄) 이식 | M |
| **RT-2** | 선회 호, 회랑, XTE | `turn.ts`, `corridor.ts` | `Route/Turn.*`, `Corridor.*` | `route-turn.test.ts`, `route-corridor.test.ts` 이식 | M |
| **RT-3** | 경보 탐지. 디스플레이 리스트의 `AlertReference`가 붙은 기하를 영역(닫힌 링)과 대조, 경보 카탈로그의 `routePlan`/`routeMonitor` 우선순위 | `look-ahead.ts`, `area-clip.ts`, `alert-catalogue.ts` | `GISLibrary/AlertDetection.*`(`s100::alert`) | `look-ahead.test.ts` 이식 + KOR_TDS 셀에서 안전등심선 교차 | M~L |
| **RT-4** | 항로 검사 | `route-check.ts` | `Route/RouteCheck.*`, `IAlertDetector` | `route-check.test.ts` 이식 | S |
| **RT-5** | 그리기. `RouteScene`, `RouteStyle`, `RouteLayer`. `examples/view`에 `--route` | `route-layer.ts` | `Route/RouteScene.*`, `RouteStyle.*`, `GISLibrary/RouteLayer.*` | 장면 단위 테스트 + 차트 위 항로 PNG(Windows·Linux) | M |
| **RT-6** | S-421 2.0 읽기·쓰기, S-421 1.0, RTZ 1.0/1.2 | web-ecdis `S421Converter.ts`, `S421V1*.ts`, `RtzConverter.ts`; KHOA `RTZReaderByPugiXml` 대조 | `Route/io/S421Reader.*`, `S421Writer.*`, `RtzReader.*`, `RtzWriter.*` | web-ecdis 테스트 4개 이식, 읽기 → 쓰기 → 읽기 왕복 | M~L |
| **RT-7** | 편집. `HitTestRoute`, `RouteEditSession`, 뷰어 연결(툴바 모드, 우클릭 메뉴, WP 표 패널, 열기·저장). 죽은 `beModifyWaypoint` 제거 | `route-editor.ts`, `apps/viewer-ol/src/route.ts` | `Route/RouteHitTest.*`, `RouteEdit.*`, `OpenS100/Route*` | 세션 단위 테스트 + 뷰어에서 손으로(이어 그리기, 끌어 옮기기, 구간에 삽입, 삭제, 뒤집기) | L |
| **RT-8** | 감시. tracker, monitor. 입력은 `OwnShipFix` 하나 | `route-tracker.ts`, `route-monitor.ts`, `own-ship-fix.ts` | `Route/RouteTracker.*`, `RouteMonitor.*`, `OwnShipFix.h` | `route-tracker.test.ts`, `route-monitor.test.ts` 이식 | M |
| **RT-9** | 시뮬레이션. 자선 모델, 오토파일럿, Track 모드, 전방 감시 영역 | `own-ship.ts`, `autopilot.ts`, `track-pilot.ts`, `look-ahead.ts`(영역) | `Route/OwnShip.*`, `Autopilot.*`, `TrackPilot.*` | 시뮬레이션 초로 완주, XTE가 XTD 안 | M |

순서: RT-0 → 1 → 2는 고정. RT-3은 0 뒤 언제든(1·2와 병행 가능). RT-4는 2·3 뒤. RT-5는 2 뒤. RT-6은 1 뒤 독립. RT-7은 5 뒤. RT-8은 2 뒤, RT-9는 8 뒤.

첫 묶음 권장: **RT-0 → RT-1 → RT-2 → RT-5** (항로가 차트 위에 그려지는 데까지), 다음 RT-6(파일), RT-3·4(검사), RT-7(편집), RT-8·9.

## 5. 주의할 점

- **측지 수치.** 웹 `geodesy.ts`는 자체 WGS 84 구현, OpenS100은 GeographicLib이다. 항정선 결과는 mm 수준으로 같아야 하지만, 이식한 테스트의 기대값은 허용 오차를 두고 옮긴다. 어긋나면 그 차이를 먼저 밝힌다.
- **S-421 판.** 들어 있는 FC는 1.0.0(2019)이고 web-ecdis 변환기는 2.0(XSD 2.0.0-20260624)과 1.0을 둘 다 다룬다. PC가 2.0 데이터를 그리는지는 RT-6에서 확인한다. S-421 표본 데이터가 `SampleData`와 `D:\s100-reference`에 없다 — web-ecdis 테스트의 픽스처를 쓴다.
- **경보 탐지의 기하.** 웹은 디스플레이 리스트 항목이 지리 좌표 기하를 들고 있다. OpenS100의 SENC 인스트럭션이 탐지에 쓸 좌표를 어떤 형태로 들고 있는지(투영 전 좌표인지)를 RT-3 첫 작업으로 확인한다. 이 단계의 크기가 여기에 달렸다.
- **줄바꿈.** 기존 소스는 파일마다 줄바꿈이 다르다. 새 파일은 저장소 기본을 따르고 기존 파일은 `git diff --stat`으로 확인한다.
- 웹에서 일부러 바꾼 두 가지(구간은 대권이 아니라 항정선, 구간 시간은 분 반올림 없이 초)는 그대로 가져온다.

## 6. 정해야 할 것

1. **모듈 위치.** 새 폴더 `Route/`와 타깃 `opens100::route`(권장) / `GISLibrary` 안. 권장 이유: `latlon`에만 의존하므로 `view`·`portrayal` 없이도 쓸 수 있고, vcpkg 기능 `route`로 따로 낼 수 있다.
2. **편집 중인 항로의 그리기.** 직접 그리기(`RouteScene` → `IRenderer`, 권장, 웹과 같음) / S-421 PC로 그리기. PC로 그리면 "그림은 카탈로그가 정한다"는 원칙에는 맞지만 회랑·선택 표시·안내선·검사 하이라이트는 PC에 없어 어차피 직접 그려야 한다.
3. **뷰어 UI의 범위(RT-7).** 지침 3(UI보다 코어)에 따라 OpenS100 뷰어에는 최소(그리기 모드, 우클릭 메뉴, 열기·저장)만 두고 WP 표 패널은 KHOA 뷰어로 미룰지.
4. **시뮬레이션(RT-9)을 라이브러리에 둘지.** 자선 모델·오토파일럿은 S-100 표준 밖이다. `route`와 다른 타깃(`opens100::simulation`)으로 떼거나 예제에만 둘 수 있다.

## 7. 범위 밖

- AIS, CPA/TCPA, 센서(NMEA·STOMP) 공급원, 기록·재생.
- 대권 구간(모델에 `routeWaypointLegGeometryType`만 보존), UKC(S-129) 연계, 불확실성 회랑.
- KHOA 뷰어 `RoutePlanner`의 교체. 이 계획이 끝난 뒤 KHOA 저장소의 계획으로 쓴다.
- 웹 쪽 `route-edit-core-plan.md`의 실행. 단, RT-5·7에서 정한 scene·session의 모양은 그 계획과 맞춘다.

## 8. 진행 기록

| 날짜 | 한 일 | 검증 |
|---|---|---|
| 2026-11-27 | 조사와 계획 작성 | — |
| 2026-12-16 | RT-0·1·2·5·6과 RT-7의 코어를 넣었다. 6절은 이렇게 정했다: ① 새 폴더 `Route/`, 네임스페이스 `s100::route`, 타깃 `opens100::route`(옵션 `OPENS100_BUILD_ROUTE`, vcpkg 기능 `route`, `view`가 의존). 파일은 `Route/` 바로 아래에 둔다(`Route/io/` 없음). ② 직접 그리기(`RouteScene` → `IRenderer`, `GISLibrary/RouteLayer`). ③ WP 표·창·리본·입력은 KHOA 뷰어에만 둔다. OpenS100에는 `RouteEditSession`(클릭·끌기·키의 뜻)과 `HitTestRoute`까지. ④ RT-8·9는 하지 않았다. **넣은 것**: `LatLonUtility/Planar`, `Route/`의 `S421Model`·`RtzModel`·`ActionPoint`·`Route`·`Turn`·`Corridor`·`RouteScene`·`RouteStyle`·`RouteHitTest`·`RouteEdit`·`RouteFile`·`S421Reader`·`S421Writer`·`RtzReader`·`RtzWriter`, `GISLibrary/RouteLayer`. **웹과 다른 점**: 예외 대신 `std::optional`/오류 문구, 단위는 NM·kn, 화면 글자는 UTF-8 바이트로 적음, 이미 범위 안인 경도는 정규화에서 그대로 둠, RTZ 1.0 쓰기 추가, 시간대 없는 시각은 UTC. **남은 것**: RT-3·4(경보 탐지·항로 검사), RT-8·9(감시·시뮬레이션), `examples/view --route`, S-421 FC에 따른 속성 진단. | `OpenS100Tests` Release x64: 416개 중 412 통과, 4개는 환경변수가 없어 건너뜀(전부터). 항로 쪽은 `Planar*`·`Route*`·`Rtz*`·`S421*` 128개. KHOA 뷰어가 이 포트로 빌드되고 화면에서 항로를 놓고 고친다(KHOA 저장소 `2026-12-13-app-on-opens100.md` R3). |
| 2026-12-25 | RT-3·4를 넣었다. **먼저 드러난 것**: 규칙이 내는 `AlertReference`가 인스트럭션에 실리지 않고 있었다(필드만 있고 채우는 코드가 없었다). `ProcessS101::LUA_ParsingDrawingInstructions`가 지금 걸려 있는 경보를 그 뒤에 만든 인스트럭션마다 싣고(인자 없는 `AlertReference`가 끝낸다), `GetSENCFromS100Common`이 SENC로 옮긴다. 그래서 디스플레이 리스트 JSON에 `alertReference`가 생겼고 샘플 셀의 기준 해시가 `74cada0555afe32c` → `658b1a11aed1a951`로 바뀌었다(그 필드를 빼면 예전 해시와 같다). **넣은 것**(`GISLibrary/`, 네임스페이스 `s100::alert`): `AlertGeometry.h`(도 단위 기하), `AreaClip`, `AlertCatalogue`(pugixml로 읽음), `AlertDetection`(`LookAheadArea`, `DetectAlerts`), `AlertDisplayList`(디스플레이 리스트 → `AlertSource`: 공간 참조가 있는 선 인스트럭션은 그 곡선만, 나머지는 피처의 기하, 세계 좌표를 `inverseProjection`으로 도로), `RouteCheck`(`s100::route::CheckRoute`, `LegIssueSummary`). **계획과 다른 점**: `RouteCheck`는 `Route/`가 아니라 `GISLibrary`(`opens100::view`)에 두었다. 항로 모듈이 차트를 모르게 두려는 것이고, 그래서 `IAlertDetector`는 만들지 않았다. 경보 쪽은 `opens100::portrayal`에 든다. 자선 상태 대신 위치·대지침로·대지속력을 받는다. **남은 것**: 날짜별 유효 기하 걸러내기(웹의 `date`), XSLT 제품의 `AlertReference`, 툴바 버튼과 팔레트 색, 뷰어에서 항로 저장·불러오기, `routeWaypointLegIssue`에 써 넣기, Linux(CMake) 빌드 확인, RT-8·9. | `OpenS100Tests` Release x64 전체 통과(5개는 외부 데이터가 없어 건너뜀). 새 테스트 37개: `AlertCatalogue`·`LookAhead`·`DetectAlerts`·`AreaClip`·`RouteCheck`는 웹 테스트를 옮긴 것, `AlertDisplayList`는 샘플 셀(플래그된 인스트럭션 61개 → 후보 6개)과 KOR TDS `101KR005G3B33`(후보 1,785개, 대각선 항로에서 경보 86건, 검사 27 ms). **뷰어**: `GISLibrary/RouteCheckLayer`(`DrawRouteCheck`, 렌더러로 하이라이트)와 `OpenS100/RoutePlanTool`을 넣었다. `R`로 항로를 놓고(끌어서 옮김, `Delete`, `Shift+R`로 지움) 바뀔 때마다 검사해 회랑 안의 하이라이트와 구간별 결과 상자를 그린다. 낱개로 연 셀과 차트(System Database, 교환 세트)가 보이는 셀을 모두 본다. `OpenS100.exe`에 키·클릭을 보내 화면으로 확인했다(끌기·삭제·메뉴는 손으로 눌러 보지 않았다). |
| 2026-12-25 | S-98 3.0.0(7.3, 11.9.6~11.9.11, 15, D-3.4, 부록 E 주 1)을 읽고 남은 일을 정했다: ① 최대 축척 데이터로만 검사 ② 안전등심선 하이라이트를 PC의 표현으로(빨간 경계와 투명 채움), 표시 하이라이트는 `INDHLT01`·`INDHLT02` ③ 항로에서 떨어진 거리를 사용자가 지정 ④ 항로 감시(현재·다음 구간, 자선 벡터, 우선순위 선택) ⑤ Uncertainty(`zoneOfConfidence`만큼 검사 영역 확장) ⑥ 화면에 없는 셀도 검사에 불러오기. **①을 넣었다**: `AlertSource::coverage`(`AlertCoverage`: 축척 분모와 영역), `AlertCoverageOf`(셀의 DataCoverage, `optimumDisplayScale`, 없으면 `maximumDisplayScale`). `DetectAlerts`는 어떤 셀이 플래그한 기하에서 검사 영역 안에 든 부분이 더 큰 축척 셀의 커버리지 하나에 모두 들어가면 그 기하를 뺀다. 커버리지 밖으로 나가는 것은 통째로 남긴다(두 번 알리는 쪽이 안 알리는 쪽보다 낫다). 축척을 모르는 셀은 빼지도 빠지지도 않는다. | 새 테스트 2개(`DetectAlerts.LeavesOutWhatACellOfALargerScaleCovers`, `KeepsAnAreaThatReachesOutOfTheCoverageOfTheLargerScale`), 전체 570개 통과(5개 건너뜀). 뷰어에서 같은 항로(축척이 다른 `101KR001G0000`·`101KR002G3000`이 겹침)의 결과가 20건 → 14건. |
| 2026-12-25 | **②를 넣었다**: `RouteCheckStyle`(`RouteCheckStyleOf`가 팔레트의 `DNGHL`·`CHYLW`를 읽는다). 알람 하이라이트(안전등심선)는 위험 색의 경계선과 투명 채움(S-98 11.9.9, D-3.4), 그 밖은 표시 하이라이트(11.9.6)로 점에 심볼 `INDHLT01`, 선에 선 스타일 `INDHLT02`, 면에 투명 채움. 뷰어는 검사한 셀의 PC로 렌더러를 받아 그 심볼과 지금 팔레트의 색으로 그린다. S-98이 말하는 "DNGHLT"라는 이름의 표현은 PC 2.0.0에 없어(색 토큰 `DNGHL`만 있다) 그 색으로 그렸다. | 전체 570개 통과(5개 건너뜀). 뷰어 화면으로 확인: 위험물에 `INDHLT01` 사각형, 구역 경계에 `INDHLT02`, 안전등심선에 빨간 경계와 채움. Dusk·Night 팔레트는 눌러 보지 않았다. |
| 2026-12-25 | **③을 넣었다**: 설정 `ENCCommon::ROUTE_CHECK_DISTANCE`(해리, 기본 0.5, 0.01~10, `settings.txt`에 저장). 설정 창 첫 탭의 "Route" 묶음에서 고친다. 뷰어의 항로 도구는 그릴 때 이 값이 바뀌었으면 새 구간의 기본값과 이미 놓은 구간의 XTL을 모두 바꾸고 다시 검사한다(그려진 회랑이 곧 검사 영역). 결과 상자에 거리를 적는다. | 전체 테스트 통과. 뷰어에서 0.2 NM으로 띄워 같은 항로가 11건 → 7건, 회랑이 좁아짐을 확인. 설정 창에 항목이 보임을 확인. 창에서 값을 고쳐 Apply 누르는 것은 눌러 보지 않았다. |
| 2026-12-25 | **RT-8(감시)을 넣었다.** `Route/`: `OwnShipFix.h`, `RouteTracker`(다음 변침점, 전타점, 지시 침로·선회율), `RouteMonitor`(XTE·DTW·BTW·TTG·ETA, 항로 이탈·변침점 접근·항로 끝 알람, `RouteMonitorAreas`). 웹과 다른 점: 시각은 초, 추적기는 항로를 복사해 든다, 선박 제원은 `ShipHandling`(최대 선회율·선회 시정수) 둘뿐. `GISLibrary/RouteCheck`: `CheckRouteMonitoring` — 지금 구간과 다음 구간의 회랑은 계획 모드 우선순위(indication)로, 자선 전방 영역(`LookAheadArea`)은 감시 모드 우선순위(안전등심선 = alarm)로 찾는다(S-98 11.9.6). 같은 객체가 둘 다에서 걸리면 더 급한 쪽 하나. **고친 것 둘**: ① `AlertDisplayList`가 곡선을 이름 붙인 인스트럭션이 선일 때만 그 곡선을 썼다. 안전등심선의 수심 라벨(SAFCON01)은 선이 아니어서 깊은 수심 구역 전체가 안전등심선으로 잡혔다. 이제 곡선을 이름 붙인 인스트럭션은 종류와 상관없이 그 곡선만 쓴다. ② `RouteCheckOptions::boundaryAlerts`(기본 `ProhAre`): 금지·특수조건 구역은 그 안에 있는 것이 아니라 경계에 닿을 때 알린다(MSC.530(106) 11.3.7, 11.4.4). 계획 검사에도 적용된다. **뷰어**: `M`으로 감시를 켜고 끈다. 센서가 없어 모의 자선이 추적기의 지시대로 항로를 60배속으로 항해한다(`RoutePlanTool::Tick`, 뷰의 타이머 200 ms). 자선(`ShipLayer`), 전방 영역, 지금·다음 구간의 하이라이트, 감시 상자를 그린다. **남은 것**: 실제 센서(NMEA) 입력, 항해자가 고르는 경보 우선순위·범주의 UI, 전방 시간·폭 설정, RT-9의 자선 모델(관성·타), Uncertainty, 화면에 없는 셀 불러오기. | 전체 테스트 585개 통과(5개는 외부 데이터가 없어 건너뜀). 새 테스트 15개: `RouteTracker` 7, `RouteMonitor` 6(웹 테스트 이식), `RouteMonitorCheck` 2. 뷰어에서 항로를 놓고 `M`을 눌러 자선이 WP 2를 돌아 다음 구간으로 넘어가고, 구역 경계에 다가가면 전방 Caution이 뜨는 것을 화면으로 확인. ①은 뷰어 화면으로만 확인했고(깊은 물에서 뜨던 Alarm이 사라짐, 계획 검사 11건 → 10건) 따로 테스트를 두지 않았다. 항로 이탈 알람은 모의 자선이 항로를 벗어나지 않아 화면에서는 보지 못했다(단위 테스트만). |
| 2026-12-26 | **Uncertainty 선택기(S-98 11.9.10)를 넣었다.** `AlertSource::uncertainty`(`UncertaintyArea`: 미터와 영역), `ZoneOfConfidenceUncertainty`(표 3: A1 5 m, A2 20 m, B 50 m, C·D·U 500 m), `UncertaintyLookup`(겹치는 셀은 최대 축척 셀의 값, 한 셀 안에서 겹치면 가장 나쁜 값, 아무 셀도 말하지 않는 곳은 0), `UncertaintyAreasOf`(`QualityOfBathymetricData`의 `zoneOfConfidence`: `horizontalPositionUncertainty.uncertaintyFixed`가 있으면 그 값, 없으면 `categoryOfZoneOfConfidenceInData`, 둘 다 없으면 U로 본다. 날짜별 zone이 여럿이면 가장 나쁜 값). `RouteCheckOptions::uncertainty`: 구간을 약 0.05 NM마다(회랑 양 끝과 항적에서 가장 나쁜 값) 물어 값이 바뀌는 곳을 이분법으로 좁히고(11.9.10.3: 확장 전 영역이 경계를 넘는 곳에서 바뀐다), 그 지점에 변침점을 끼워 넣고 한계를 넓힌 항로의 회랑(`RouteCorridorOf`)을 찾는다. 결과는 `LegCheck::uncertainty`(구간별 미터)와 `extended`(넓힌 회랑). 감시의 전방 영역은 영역 안에서 가장 나쁜 값만큼 양옆과 앞으로 넓힌다(`lookAheadUncertainty`). **뷰어**: 설정의 Route 그룹 체크박스와 `U` 키(`ENCCommon::ROUTE_CHECK_UNCERTAINTY`, settings.txt에 저장), 넓힌 회랑은 보라색 점선, 상자에 구간별 확장값. **안 한 것**: 수직 불확실성, S-102 대체 시 `QualityOfBathymetryCoverage` 값(11.9.10.2), 항로 양 끝의 진행 방향 확장, `fixedDateRange`에 따른 zone 선택. | 새 테스트 5개(`RouteCheckUncertainty`), 전체 590개 통과(5개 건너뜀). 뷰어에서 같은 항로에 `U`를 누르면 구간 1 +13 m, 구간 2 +500 m로 넓어지고 10건 → 12건. 설정 대화상자의 체크박스는 눌러 보지 않았다. |
| 2026-12-26 | **화면에 없는 셀도 검사한다.** 보이는 셀만 여는 차트(System Database, 교환 세트)에 항로가 지나는 셀을 묻는다. `LayerContainer::LayersWithin(영역들, 한도)`: 커버리지가 그 영역(구간마다 회랑과 Uncertainty 여유 0.3 NM을 더한 상자)에 닿는 데이터셋을 화면과 표시 축척에 상관없이 큰 축척부터 한도(뷰어는 24)까지 준다(`DatasetsWithin`). `DatasetLayerSet::hold`: 그려지고 있거나 캐시에 있으면 그 레이어를, 아니면 그 자리에서 열어(작업 스레드를 쓰지 않는다) 다음 호출이 빼 놓을 때까지 들고 있는다. 표현 설정이 바뀌면 캐시와 함께 버린다. 그리지는 않는다. 작은 축척 셀이 플래그한 것은 `AlertSource::coverage` 규칙이 그대로 뺀다. **뷰어**: `RoutePlanTool`이 지도를 다시 그린 뒤와 변침점을 놓거나 끌어 놓은 뒤에 묻고, 상자에 "Charts beyond the view: N checked"와 한도를 넘어 못 연 수를 적는다. **안 한 것**: 표시 축척이 없는 데이터셋(커버리지 선택에 들지 않는다), 180도 자오선을 넘는 구간, 끄는 동안의 갱신(놓을 때 한다), 여는 동안의 진행 표시(셀을 여는 만큼 화면이 멈춘다). | 새 테스트 3개(`DatasetLayerSetTest` 2, `DatasetsWithin` 1), 전체 593개 통과(5개 건너뜀). 뷰어(System Database 차트, 1:252,000)에서 같은 항로가 10건 → 436건(화면에 없던 큰 축척 셀 18개), 더 확대해 항로 대부분이 화면을 벗어나도 436건 그대로(20개). |
