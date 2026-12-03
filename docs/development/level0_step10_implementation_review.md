# Phase 0 STEP 10 — 初期実装レビュー

対象: [79c98a8](https://github.com/ririmon22/radius-lab/commit/79c98a8526d62411f931ed0fb2039aa803e87edd)。2026-12-03。参照: [詳細設計](level0_step06_detailed_design.md)、[STEP 09](level0_step09_datapath_poc.md)、[試験仕様](level0_step06_test_specification.md)。Git上の静的確認であり、ローカルビルド・QEMU・生証跡は独立再検証していない。承認済み要求は変更しない。

## 判定
STEP 10受入保留。3バイナリの初期実装、ローカルビルドと単体試験成功はコミット報告で確認。カーネル連携とQEMU実測は未実施。実行環境の安全上の制約で中断した項目は保留を維持し、具体的な判定理由は不明。制約の回避は行わない。

| 項目 | 状態 | 根拠・不足 |
|---|---|---|
| supplicant | 実装済み・不足 | main.c、probe.c。既存wpa_supplicantへの接続、操作メニュー、STATUS、UDP往復。専用子の起動管理、独立した失敗状態、試行相関は不足 |
| switch_controller | 実装済み・不足 | main.c、policy.c、datapath_nft.c、links.c。認証監視、期限、Netlink。独立した認可判断・セッション相関、完全な読戻しとカウンタ取得は不足 |
| radius_controller | 実装済み・不足 | main.c、results.c。子管理、準備ログ、結果分類。専用リスナー確認、登録管理、試行・NAS・起動世代相関は不足 |
| 共通処理 | 実装済み・不足 | app.c、control.c。設定、単調時計、子管理、ソケット。詳細設計の非同期イベント契約・構造化ログ未実装 |
| ビルド | 実施済み（報告） | Makefile、3バイナリ。独立再現・各ゲストのリンク先は判定不能 |
| 単体試験 | 実施済み（報告） | tests/step10/unit.c。設定重複、鮮度・期限、再起動フェンス、結果分類。全設計要求の合格ではない |
| カーネル連携 | 未実施 | tests/step10/kernel_lease.c のコードあり。実測なし |
| 設定テンプレート | 未確認 | 対象コミットの変更一覧に追加なし。下記キー一覧は静的確認であり配布済みテンプレートではない |
| 起動・終了手順 | 未確認 | 対象コミットに追加なし。下記はコードから確認した操作契約 |
| API一覧・構成図・状態遷移 | 本レビューで暫定記録 | 完成設計の承認ではない |
| QEMU動作 | 未実施 | コミット明記。STEP 09のPoC結果を新規C実装の合格に流用しない |
| OVS | 保留 | STEP 09の脆弱性評価・比較保留を維持 |

## 実装の構成（静的確認）
```mermaid
flowchart LR
 A[supplicant A/B] --> C[common/control]
 C --> W[wpa_supplicant]
 A --> P[UDP probe]
 S[switch_controller] --> C
 S --> Y[policy]
 S --> N[datapath_nft / links]
 N --> K[Linux kernel]
 C --> H[hostapd]
 R[radius_controller] --> F[FreeRADIUS child]
 R --> L[results reader]
 H --> F
```
## API・設定・操作（現行コード）
| モジュール | 主な関数 |
|---|---|
| common/app | config_load, mono_ms, child_start/status/stop, menu_next |
| common/control | control_open/request/ok/event/close（wpa_ctrl） |
| supplicant/probe | probe_open/reset/send/read |
| switch/policy | session_invalidate/observe, policy_lease |
| switch/datapath | dp_open/apply/read/close |
| switch/links | links_open/changed/close, link_verified |
| radius/results | results_open/poll/line |

設定キー: supplicant=control/interface/local/peer/port、switch=bridge/port_a/port_b/mac_a/mac_b/control_a/control_b/radius_session_seconds、radius=radiusd/raddb/results。MakefileのHOSTAP_SRC、BUILD、libmnl/libnftnl依存を確認。現行バイナリは各1個の設定ファイル引数を受け取る。supplicantはstart/stop/status/send/result/quit、switchはstatus/close/resync/quit、radiusはstart/stop/status/result/quit。実際の起動順・権限・終了時の閉鎖と復旧は未検証。

```mermaid
stateDiagram-v2
 [*] --> IDLE
 IDLE --> REQUESTED: start
 REQUESTED --> SUCCESS: EAP成功とSTATUS一致
 REQUESTED --> UNKNOWN: 失敗または期限
 SUCCESS --> UNKNOWN: 失敗・期限・状態不一致
 SUCCESS --> IDLE: stop
 UNKNOWN --> REQUESTED: start
```
上図は端末の現行状態のみ。詳細設計のFAILED等は不足。Switchは観測・認証イベント・期限から許可を判断し、radiusはoffline/starting/ready-observed/failedを表示する。両者の完全な状態遷移と実測は未確認。

## 詳細設計との差分と受入残件
- 同期制御APIとNetlink待ち、ログ入出力の遅延が監視・閉鎖期限に与える影響を評価。設計の非同期要求ID・接続世代・有界キュー契約は未達。
- 認証と独立した認可の分離、RADIUS結果とNAS・試行の相関をレビュー。現行policy_leaseは2端末のaccepted/fresh/deadlineを評価するが、STEP 09の独立したローカル認可入力と同等である証拠なし。
- dp_readは集合要素と期限を読戻すが、全ルール、チェーン、カウンタの読戻し・再起動時の既存テーブル処理は未達。初期化失敗時を含む閉鎖保証は判定不能。
- 既存プロセスに接続するsupplicant/switchと、fork/execを用いるradiusは詳細設計の子管理契約との差分あり。設定の所有権、準備状態、終了と回収をレビュー。
- 認証状態の独立した失敗分類、受信試行の識別、構造化ログ、操作手順、設定テンプレート、役割別構成図と状態遷移の完成版が必要。
- STEP 09の残課題（RADIUS停止、新規・既存セッション、期限、遅着・順序、実stream断、時刻差、OVS比較）とRFC 9190/OCSP/CRL/パッチレビューを維持。
- 受入に必要な証跡: 各バイナリの再現ビルドと単体試験記録、専用ゲストでのカーネル連携試験の結果、QEMUでの起動・停止・状態確認の実測。安全上の制約で実施不能なものは未実施または判定不能のまま報告し、ユーザーレビューを待つ。

STEP 11移行は保留。実装変更・試験実行は本レビューの対象外。生鍵・秘密情報を記録しない。
