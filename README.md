# RiskTree - What-if Portfolio Risk Analyzer

## 사용자 프로그램과 보고서용 실험 도구

사용자 프로그램의 메뉴는 Dashboard, Portfolio, Historical Analysis,
What-if Simulator, Scenario Comparison, Help / Exit의 6개입니다.
숫자 1~6으로 이동하며 도움말 단축키 h/?는 6번 화면입니다.
`risktree --help`, `risktree --demo`는 유지하며 `risktree --benchmark`는 지원하지 않습니다.
일반 `make`는 벤치마크 구현을 컴파일/링크하지 않습니다.

벤치마크는 보고서용 별도 실험 도구입니다.

```sh
make benchmark
# 별도 실행파일을 빌드만 하기:
make build/risktree_benchmark
# 기본 결과: results/benchmark.csv
./build/risktree_benchmark results/report-experiment.csv
./build/risktree_benchmark --help
```

Windows에서는 실행파일명에 .exe가 붙습니다. 현재 빌드된 파일은 PowerShell에서
`.\build\risktree.exe`, `.\build\risktree_benchmark.exe results/report-experiment.csv`로 실행합니다.
GNU make의 Windows 빌드 전용 명령은 `make build/risktree_benchmark.exe`입니다.
도구는 AppController나 FTXUI 없이 BenchmarkRunner와 자료구조만 사용합니다.
고정 seed, 반복 측정, 중앙값, 정확성 대조, CSV 형식과 기존 결과 파일은 유지합니다.
CSV는 실행할 때 생성되며 기본 경로로 재실행하면 해당 파일을 덮어씁니다.
results/는 Git 추적에서 제외되며 일반 프로그램 실행에는 필요하지 않습니다.
`make test`는 실험 코드의 정확성 테스트도 포함하므로 BenchmarkRunner를 링크합니다.
도구의 소스는 tools/benchmark_main.cpp이며 소스 패키지에도 포함됩니다.

내용 패널이 넘칠 때 입력창 밖에서 PageUp/PageDown으로 페이지 단위 이동,
Home/End로 처음/마지막 내용을 볼 수 있습니다. 화살표는 계속 메뉴 이동에 사용합니다.
입력창의 Home/End는 커서 이동을 유지합니다. 화면 전환/CSV 불러오기/예제 복원은 스크롤을 초기화합니다.
80x20에서 종목 30개의 모든 행과 마지막 오류 피드백 접근, 입력창 키 보호,
100x30으로 크기 변경 후 스크롤 동작을 FTXUI 렌더링 테스트로 검증합니다.

## 보유 종목 편집 화면 (이슈 #13)

Portfolio 화면(2)에서 e를 누르면 편집기를 엽니다. 위쪽 목록에서 화살표로 종목을 선택하면
티커·수량·평균 매수가가 입력창에 표시됩니다. Tab/Shift+Tab으로 목록·입력·버튼을 이동합니다.
Add/Change/Delete 또는 Save CSV/Load CSV를 선택하고 Enter로 실행 의사를 확인합니다.
확인 중 Esc는 취소이며, 일반 편집 중 Esc 또는 Back은 포트폴리오 화면으로 돌아갑니다.
확인 중에는 필드와 선택을 고정하여 확인 대상이 바뀌지 않도록 합니다.
입력창에서는 q/h/숫자를 문자로 입력합니다. 목록 선택은 가상화된 스크롤로 긴 목록도 접근 가능합니다.

수량은 유한 양수, 평균 매수가는 유한 0 이상이어야 합니다. 중복 티커는 거부합니다.
편집기는 입력만 해석하며 포지션 검증·변경은 Portfolio, 전체 상태 갱신은 AppController가 수행합니다.
변경 후 과거 분석과 기본 What-if 시나리오/비교를 모두 재생성하고 성공 시에만 적용합니다.
신규/변경 티커에는 이미 불러온 가격 이력이 필요합니다. 임의 가격을 생성하지 않습니다.
가격 이력이 없다면 먼저 해당 티커 가격을 포함한 CSV를 불러오세요.
삭제 후 가격 이력은 보존하여 재추가와 재시작 후 CSV 복원을 지원합니다.
마지막 보유 종목을 지우면 분석·시나리오가 빈 상태가 됩니다.

CSV 편집기 기본 경로는 portfolio.csv/prices.csv이며 별도 변경 가능합니다.
Save CSV는 현재 보유내역과 전체 가격 이력 두 파일을 저장하며 덮어쓰기 확인을 표시합니다.
Load CSV는 두 파일을 읽고 분석/시나리오까지 유효한 경우에만 상태를 교체합니다.
동일 경로에 두 종류의 파일을 저장하는 것은 거부합니다.
저장은 두 파일 전체에 대한 원자적 작업이 아닙니다. 디스크 오류 등으로 일부만 저장될 수 있으며
오류 메시지에 이를 명시합니다. 저장/불러오기 실패는 메모리의 기존 포트폴리오를 바꾸지 않습니다.
저장된 주가에는 실제/가상 데이터 출처 메타데이터가 없으므로 다시 읽을 때 사용자 제공 데이터로 표시합니다.

CSV 저장 대상은 weakly_canonical로 기존 상위 폴더의 symlink/junction을 해석한 뒤 비교합니다.
아직 없는 동일 목적 파일을 서로 다른 디렉터리 별칭으로 지정해도 첫 쓰기 전에 거부합니다.
이미 존재하는 파일의 동일성 검사는 equivalent도 유지합니다.
디렉터리 별칭 회귀 테스트는 새 파일 미생성, 기존 파일 보존, 다른 파일명 정상 저장·복원을 검증합니다.
Windows에서 symlink 생성 권한이 없으면 테스트가 그 사례를 명시적으로 건너뛰거나
build/csv-alias-fixture의 real/alias 디렉터리 junction을 사용합니다.

## 과거 위험 시각화 (이슈 #14)

Historical Analysis(3)에서 e를 누르면 날짜 입력과 Canvas 그래프 화면을 엽니다.
시작/종료 날짜는 YYYY-MM-DD이며 양 끝을 포함합니다. 날짜를 편집하면 즉시 재조회합니다.
Apply로 다시 조회하거나 Full period로 전체 기간과 현재 앱 데이터의 스냅샷을 다시 불러옵니다.
Tab/Shift+Tab으로 이동하고 Esc/Back으로 돌아갑니다.

실제 사용된 첫/마지막 관측일, 가치 변화, 기간 수익률, 최고/최저값과 날짜,
MDD 비율과 시간 순서의 고점→저점을 RiskAnalyzer 결과에서 표시합니다.
MDD 고점부터 저점까지의 가격 경로를 빨간색, 나머지는 청록색으로 표시합니다.
P와 T는 각각 MDD 고점/저점이며 압축되어 같은 열에 있으면 *로 표시합니다.
수직 축척은 선택 기간의 실제 최저~최고 가치, 수평 간격은 관측일 순서 기준입니다.
거래 공백을 임의의 가격으로 채우지 않습니다. 좁은 차트에서는 여러 관측값이 같은 열에 겹칠 수 있습니다.

일치하는 관측일이 없는 기간, 잘못된 날짜/역전 기간에는 이전 지표·그래프를 숨기고 안내합니다.
단일 관측일도 분석 가능하며 수익률/MDD는 0입니다. 동일 가격은 수직 중앙에 그립니다.
낙폭이 0이면 가짜 MDD 구간이나 P/T 표시를 생성하지 않습니다.
화면 개방/전체 기간 복원 시 RiskAnalyzer를 구축하며, 날짜 조회는 O(log N),
실제 그래프의 전체 선택 값 투영/렌더링은 O(K)입니다. 금융 계산을 UI에 중복 구현하지 않습니다.
