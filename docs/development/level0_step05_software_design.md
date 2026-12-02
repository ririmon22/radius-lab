# Level 0 STEP 05 — ソフトウェア基本設計

状態：レビュー案。STEP 04承認済み。図、ファイル名、インターフェース、時間設定は設計候補。構築・本実装・動作試験は未実施。Level 0ではIEEE 802.1X・RADIUS・EAP-TLSと平文試験通信の転送制御を扱う。Linux Bridge＋nftablesを実装順の第一候補、OVS＋OpenFlowを第二候補とし、採用方式はレビューと比較試験で決める。 [STEP 04基本設計](level0_step04_system_design.md) · [STEP 03 Switch比較](level0_step03_oss_selection.md) · [STEP 03 認証OSS調査](level0_step03_authentication_oss.md)

## 1. ディレクトリとプロセス

以下は将来の配置案。今回作成する成果物は本書のみ。

```text
Makefile
src/
  common/       config.c event_loop.c log.c child.c hostap_ctrl.c
  supplicant/   main.c menu.c session.c probe.c
  switch/       main.c menu.c auth_monitor.c policy.c datapath.h
                datapath_nft.c datapath_ovs.c
  radius/       main.c menu.c server.c result_reader.c
config/
  examples/     supplicant-a.conf supplicant-b.conf switch.conf radius.conf
tests/
  unit/         common/ supplicant/ switch/ radius/
  integration/ fixtures/ scenarios/
build/          自作バイナリ・オブジェクト・試験出力
```

| VM | 自作プロセス | 独立OSSプロセス・依存 | 起動責任候補 |
|---|---|---|---|
| A/B | 各 `level0-supplicant` | 各 `wpa_supplicant` | アプリが試行専用の子を直接起動。初期隔離とシリアル起動順はSTEP 04の候補に従う。 |
| Switch | `level0-switch` | ポートごとのhostapd。OVS時はovsdb-server・ovs-vswitchd。AはカーネルBridge/nf_tables | 初期閉鎖を確認してからアプリが管理対象のhostapdを起動。データパス基盤とOVSデーモンの初期準備は承認済みの構築手順。Controllerは共有デーモンの停止を担当しない。 |
| RADIUS | `level0-radius` | FreeRADIUSの前景プロセス | アプリが専用子を直接起動・停止し、結果ファイルを監視。既存サービスは管理しない。 |

同じSupplicantバイナリを別設定で使用する。設定の必須項目候補は端末ID、IF名、ローカル・対向試験アドレス、OSS設定パス、制御ソケット、実行ID。Switchは論理ポート・実IF対応と方式、RADIUSは実行ファイル・設定ルート・ログパスを持つ。秘密鍵・共有秘密はOSS側の権限制限された設定に置き、自作側は参照先や運用識別子だけを持つ。 [STEP 02のVM設計](level0_step02_network_design.md) · [STEP 04の責務](level0_step04_system_design.md)

### 共通ソース

| ファイル | 責務 |
|---|---|
| `config.c` | 設定の境界検証。必須値、重複、ポートとパスの整合を起動前に確認。候補形式は単純なキーと値。 |
| `event_loop.c` | fd、期限、停止通知を一箇所で待機。コールバックの実行時間とキュー長を制限。 |
| `log.c` | 時刻と識別子を付けたイベント記録。許可されたフィールドのみ出力。 |
| `child.c` | 絶対パスと引数配列で子を起動し、対象PIDの監視・停止・回収を扱う。 |
| `hostap_ctrl.c` | wpa_ctrlの要求口・イベント監視口、応答分類、再接続通知。鍵・証明書の内容を扱わない。 |

## 2. イベントループとIPCの共通方針

各アプリは**状態を変更するスレッドを1本**とする。第一候補はLinuxで `poll`、`timerfd`、`signalfd`。入力（仮想シリアルのstdin）、OSS IPC、UDP、タイマー、終了シグナルをイベント化する。Switchは同じ周期内で失効・機器断を新規許可より先に処理する。処理件数の上限を設け、読取りの多いソケットやログで期限処理が飢餓状態にならないことを試験する。 [poll](https://man7.org/linux/man-pages/man2/poll.2.html) · [timerfd](https://man7.org/linux/man-pages/man2/timerfd_create.2.html) · [signalfd](https://man7.org/linux/man-pages/man2/signalfd.2.html)

`wpa_ctrl_request` と `wpa_ctrl_attach` は応答待ちがある。単一ループでの最悪待ちが遮断予算を超えるため、要求・attach・再接続用の**専用ワーカー**を各アプリで必要な接続単位に設ける案を優先する。監視口はattach完了後にループへ所有権を移し、要求口はワーカー所有とする。ハンドルを並行使用しない。完了は `eventfd` で通知し、リクエストIDと世代で古い完了を棄却する。ワーカー数・キュー長は上限を持たせ、タイムアウト時に再試行を重ねない。ループ側の期限を過ぎた要求がOSSで実行済みの場合は、状態読戻しと閉鎖で収束させる。ワーカーは判定やデータパス制御を行わない。代替は公開Unixソケット仕様を直接扱う非同期クライアントで、実装範囲が増えるためSTEP 06で比較する。 [hostap公式制御API](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) · [公式2.11のwpa_ctrl.cを含む配布物](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [eventfd](https://man7.org/linux/man-pages/man2/eventfd.2.html)

| IPC | 運用の制約 |
|---|---|
| wpa_ctrl / hostapd ctrl_iface | ローカルUnixソケット。要求とイベントを分離し、`OK`・`FAIL`・timeoutと現行状態を区別。接続先パスとアクセス権を固定。 |
| Netlink / OVSDB・OpenFlow | Switch内。非同期の送信、応答、統計取得。構成AはseqとACK、BはJSON-RPC ID・XID・cookieとBarrierを照合。 |
| OSプロセス監視 | `posix_spawn`、`waitpid`、`SIGTERM`。起動成功は子の存在のみ。各OSSのIPC応答・データ面の準備判定を別に持つ。 |
| FreeRADIUS linelog | ローカルのアクセス制限付きファイル。定期読取り候補。行長と読取り量を制限し、更新・ローテーション・欠測を記録する。 |
| A↔B試験通信と運用操作 | UDP試験SocketとVMごとの仮想シリアル。シリアルにメニューを表示。遠隔管理の待受けは設計に含めない。 |

[POSIX spawn](https://pubs.opengroup.org/onlinepubs/9799919799/functions/posix_spawn.html) · [POSIX wait](https://pubs.opengroup.org/onlinepubs/9799919799/functions/wait.html) · [RFC 7047](https://www.rfc-editor.org/rfc/rfc7047.html) · [OpenFlow仕様](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf)

## 3. Supplicant A/B · FUNC-02・06、L0-T01〜03・09

### ソフトウェア構成図

```mermaid
flowchart LR
    T["仮想シリアル"] --> A["level0-supplicant<br/>A/B同一バイナリ"]
    CF["A/B別の個体設定"] --> A
    A <-->|wpa_ctrl| W["wpa_supplicant · FUNC-02"]
    W --> X["OpenSSLによるEAP-TLS"]
    W <-->|EAPOL| N["アクセスNIC"]
    A <-->|合成UDP| N
```

### モジュール関連図

```mermaid
flowchart LR
    M["main.c / event_loop.c"] --> U["menu.c"]
    U --> S["session.c"]
    S <-->|要求と観測| W["hostap_ctrl.c"]
    S --> P["probe.c"]
    M --> C["config.c / child.c"]
    S --> L["log.c · FUNC-06"]
    P --> L
```

| ファイル | 責務 |
|---|---|
| `main.c` | 設定、子の所有、イベントループ、起動と終了の調整。 |
| `menu.c` | 状態表示、認証開始・停止、試験送信、終了の入力検証。 |
| `session.c` | 操作要求、EAPイベント、STATUSと世代の照合。Switchの認可適用は端末の観測から推定しない。 |
| `probe.c` | UDP送受信の連番と実受信の照合。試行ごとの結果を生成。 |

### 処理フロー

```mermaid
flowchart TD
    U["認証開始または停止"] --> W["要求を発行し受理を表示 · L0-T09"]
    W --> E["現行EAPイベントとSTATUSを照合"]
    E --> P{"端末側の結果が確認できたか"}
    P -->|成功| T["利用者が試験送信を選択可能"]
    P -->|失敗・不明| R["理由を記録し一般送信を停止"]
    T --> Q["実受信を別に判定 · FUNC-06"]
```

### 起動・終了シーケンス

```mermaid
sequenceDiagram
    participant U as 運用者
    participant A as 端末Cアプリ
    participant W as wpa_supplicant
    Note over U,W: 明示開始前はアクセス側で認証交換を隔離する候補
    U->>A: A/B別設定で起動
    A->>W: 専用子を起動、制御口を接続
    A->>W: LOGOFFとSTATUSで初期化を確認
    U->>A: 認証開始
    A->>W: LOGON、隔離解除は承認済み手順
    W-->>A: 受理とEAP結果は別イベント
    U->>A: 終了
    A->>A: 試験送受信を止める
    A->>W: LOGOFFを要求、期限内に確認
    A->>W: 所有する子を終了・回収
    A->>A: 監視口・ワーカー・Socketを閉じる
```

### 状態遷移

```mermaid
stateDiagram-v2
    [*] --> Initial
    Initial --> Idle: 初期状態確認
    Idle --> Requested: LOGON要求
    Requested --> Authenticating: 現行試行のEAP開始
    Requested --> Uncertain: 応答不明または期限
    Authenticating --> EapSucceeded: 成功イベントと状態
    Authenticating --> EapFailed: 認証失敗
    Authenticating --> Uncertain: リンク・IPC喪失
    EapSucceeded --> Stopping: LOGOFFまたは終了
    EapFailed --> Idle: 再試行準備
    Stopping --> Idle: ローカル非認証を確認
    Stopping --> Uncertain: 状態確認不能
    Uncertain --> Initial: 再接続と状態初期化
```

認証の状態と試験結果は独立して保持する。通常メニューは「状態」「認証開始」「認証停止」「試験送信」「終了」。単体・結合試験の未認証フレーム生成は専用試験入力を使用し、端末のメニューによる遮断の見かけを避ける。LINK upで自動認証する構成の場合は、明示起動方式をSTEP 06で比較する。 [wpa_supplicant公式2.11配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [STEP 04の初期化方針](level0_step04_system_design.md)

| 主要インターフェース候補 | 入力・結果 |
|---|---|
| menu → session `request_start`／`request_stop` | 端末・操作ID。投入結果を返し、完了を別イベントで通知。重複開始時は現在の要求を返す。 |
| hostap_ctrl → session `on_wpa_event` | 接続世代、文字列長と型。STATUS読戻しで世代が一致すれば状態に反映。 |
| session → hostap_ctrl | `wpa_ctrl_open/attach/request/recv/get_fd/close`。要求 `LOGON`、`LOGOFF`、`STATUS`。 |
| menu → probe `start_probe` | 対向アドレスと試行ID。送信と対向実受信は別のイベント。 |

| 主要データ構造 | 候補フィールド |
|---|---|
| `SupplicantConfig` | node_id、IF、ローカルと対向Socket、制御パス、OSS設定参照。 |
| `SupplicantSession` | 起動・制御接続・試行の世代、要求ID、EAP状態、最終STATUS、期限。 |
| `ProbeRun` | 実行ID、試行ID、方向、連番、送受信時刻、結果と理由。 |

## 4. Switch · FUNC-03・04・06、L0-T04〜07・10・11

### ソフトウェア構成図

```mermaid
flowchart LR
    A["アクセスA"] --> D["方式別のデータパス · FUNC-04"]
    B["アクセスB"] --> D
    H["2つのhostapd制御口<br/>RADIUS中継"] --> C["level0-switch"]
    C <-->|"方式A Netlink または 方式B OVSDB/OpenFlow"| D
    H <-->|S–R専用経路| R["FreeRADIUS"]
```

### モジュール関連図

```mermaid
flowchart LR
    H["hostap_ctrl.c"] --> A["auth_monitor.c"]
    A --> P["policy.c"]
    M["main.c / menu.c"] --> P
    P --> D["datapath.h"]
    D --> N["datapath_nft.c"]
    D --> O["datapath_ovs.c"]
    N -->|適用結果| P
    O -->|適用結果| P
    P --> L["log.c · FUNC-06"]
```

| ファイル | 責務 |
|---|---|
| `main.c`・`menu.c` | 起動順、方式選択、子の管理、状態・統計表示、閉鎖・再同期要求。 |
| `auth_monitor.c` | ポート別hostapd監視、`STA <MAC>` 照会、起動／IF／認証世代照合。STA観測から証明書検証理由を推定しない。 |
| `policy.c` | 許可条件と期限、現行A/B世代、方向別転送の希望と確認状態を管理。生のNetlinkやOpenFlowを扱わない。 |
| `datapath.h` | 論理ポート解決、適用・解除、読戻し・統計の共通契約。 |
| `datapath_nft.c` | ifindex/rtnetlink、期限付きnft集合、バッチ／ACK／読戻し。 |
| `datapath_ovs.c` | OVSDB / ofport、OpenFlow、cookieとXID、既定dropと方向別明示出力、期限付きフロー。 |

### 処理フロー

```mermaid
flowchart TD
    E["STA・リンク・データパス・期限イベント"] --> V{"現行世代と健全性を確認"}
    V -->|不明・断・失効| C["許可更新を止め両方向を閉じる"]
    V -->|確認| P{"両端で現行認可が有効"}
    P -->|いいえ| C
    P -->|はい| G["方向別許可を期限付きで適用"]
    G --> R{"現行ルールと応答を照合"}
    R -->|一致| F["転送適用成功を記録"]
    R -->|不一致・期限| C
    C --> K["ルール・カウンタ・観測で遮断確認 · L0-T10"]
```

### 起動・終了シーケンス

```mermaid
sequenceDiagram
    participant A as Controller
    participant D as 方式別データパス
    participant H as hostapd A/B
    A->>D: ポート解決、旧許可無効化、既定拒否読戻し
    D-->>A: 閉鎖確認
    A->>H: 専用子を起動し制御口を接続
    H-->>A: ポート別の現行STA観測
    A->>A: 新しい認証世代を受け付ける
    Note over A,D: 終了は認証処理の停止より閉鎖を先行
    A->>D: 更新停止、許可削除、閉鎖読戻し
    D-->>A: 閉鎖確認または異常
    A->>H: 所有する子を停止・回収
    A->>A: IPC・ワーカー・運用ログを閉じる
```

### 状態遷移

```mermaid
stateDiagram-v2
    [*] --> ClosedUnverified
    ClosedUnverified --> Closed: 実ルール読戻し
    Closed --> Applying: 両端の現行認可
    Applying --> Forwarding: 全方向適用確認
    Applying --> ClosedUnverified: エラー・期限・世代変更
    Forwarding --> ClosedUnverified: 失効・切断・ヘルス異常
    ClosedUnverified --> ContainmentUnknown: 閉鎖未確認
    ContainmentUnknown --> ClosedUnverified: 経路を遮断し再同期
    Closed --> Stopped: 終了処理
```

通常メニューは「ポート・世代と認可状態」「方向別ルール・統計」「全閉鎖」「閉鎖から再同期」「終了」。手動で一般転送を開く操作は設けない。起動前に閉鎖が読戻せない場合はアクセスリンクを閉じたまま異常を表示。通常終了の閉鎖が確認できない場合は失敗を記録し、独立遮断を使える構成ならそれを実行し、その結果も照合する。停止前のソケットの書込み成功だけで遮断を報告しない。 [STEP 04の障害設計](level0_step04_system_design.md) · [nftables Netlink仕様](https://docs.kernel.org/netlink/specs/nftables.html) · [OVS固定版設定](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.xml)

| 共通インターフェース候補 | 入出力・契約 |
|---|---|
| `resolve_ports` | 論理ポート一覧→バックエンドから読戻したポートと世代。接続・IFの再生成で再解決。 |
| `apply_policy` | 方向別の希望状態、両端の世代、期限、要求ID→投入結果。完了は実状態を取得して通知。 |
| `invalidate` | 対象世代と閉鎖理由→許可削除と閉鎖読戻しを要求。既に閉じた対象に繰り返し可能。 |
| `read_policy`、`read_counters` | 論理ポートと世代→現ルール、観測点別統計。要求世代と異なる値を反映しない。 |
| auth_monitor → policy | 接続／ポート／認証世代と現行STA状態、失効・切断理由。証明書理由はRADIUSの診断経路に残す。 |

結果候補は投入済み、適用確認済み、遮断確認済み、再試行、失敗、不明。pending操作のたびに要求IDとベース世代を持たせる。許可の書込みは方式ごとに順序を管理し、応答不明の接続は再同期を終えてから新たな許可操作を受け付ける。旧操作のACKだけで現在の状態を更新しない。遅着で旧許可がデータパスに残る可能性もあるため、収束時に世代の一致しない許可を削除して読戻す。OVSのBarrierは同一接続上の順序確認に使い、原子更新の保証として扱わない。 [ONF OpenFlow](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf)

| 主要データ構造 | 候補フィールド |
|---|---|
| `PortBinding` | 論理ID、IF名、実ポート、ポート／バックエンド世代、リンク状態。 |
| `AuthObservation` | STA MAC、ポート・hostapd・認証世代、観測時刻、状態、根拠。 |
| `Authorization` | A/B各世代の許可・拒否・不明、セッション期限、ポリシー照合参照。 |
| `DatapathView` | 希望・確認済みルール、方向、対象世代、許可期限、カウンタ。 |
| `PendingOperation` | 要求ID、世代、処理期限、適用結果。Netlink seqやOpenFlow XIDはアダプター内で保持。 |

### 実装順の比較

| 候補 | 初期工数・価値 | 先行に必要な確認 |
|---|---|---|
| 第一候補 A | 2ポート構成に対しOSSプロセスと制御プロトコルが少ない。先にEAPOL、既定拒否、期限失効と共通契約を検証しやすい。 | bridge input/outputを含む行き先、バッチ反映と期限、カーネルの実パケット遮断。 |
| 第二候補 B | OVSDB/OpenFlowの接続・同期・internal portを追加する工数がある。多段ルールや統計を方式別に拡張しやすい。 | internal portでのEAPOL、secureとローカル制御、ovs-vswitchd停止時のカーネルキャッシュ、ルール再同期。 |

工数と性能は予測。Aを先に実装する妥当性は、同条件でのEAPOL配送、双方向遮断、残存許可の上限、運用工数とログの可観測性で比較する。共通インターフェースによるBのPoCも残す。 [STEP 03比較 SW-01〜05](level0_step03_oss_selection.md)

## 5. RADIUS · FUNC-02・03・06・07、ABN-05〜07

### ソフトウェア構成図

```mermaid
flowchart LR
    U["仮想シリアル"] --> C["level0-radius"]
    C -->|子の起動・停止| R["FreeRADIUS · FUNC-02/03"]
    H["Switchのhostapd"] <-->|RADIUS UDP/1812| R
    R --> O["OpenSSLと登録台帳"]
    R --> L["専用linelog"]
    L --> C
```

### モジュール関連図

```mermaid
flowchart LR
    M["main.c / event_loop.c"] --> U["menu.c"]
    U --> S["server.c"]
    M --> R["result_reader.c"]
    S --> C["child.c / config.c"]
    S --> L["log.c"]
    R --> L
    R -->|結果と欠測| U
```

| ファイル | 責務 |
|---|---|
| `main.c`・`menu.c` | 設定とループ、状態・最近の結果・開始・停止・終了を提供。 |
| `server.c` | 指定された子だけを管理し、起動中・稼働観測・異常終了を通知。 |
| `result_reader.c` | linelogをファイル識別子と読取り位置で追跡し、改行までの完全行を解析。拒否理由、欠測、重複候補を別に記録。 |

### 処理フロー

```mermaid
flowchart TD
    U["開始・停止指示"] --> S["子のライフサイクルを更新"]
    L["読取り周期"] --> R["結果ファイルの差分を読取"]
    R --> V{"完全な行で項目は妥当か"}
    V -->|はい| E["認証・認可・応答の観測を記録 · FUNC-06"]
    V -->|いいえ| X["部分行を保留または欠測を記録"]
    S --> H["プロセス状態を記録 · FUNC-07"]
```

### 起動・終了シーケンス

```mermaid
sequenceDiagram
    participant U as 運用者
    participant A as RADIUS Cアプリ
    participant R as FreeRADIUS
    participant L as linelog
    U->>A: 開始
    A->>L: ログファイルを識別、実行境界を記録
    A->>R: posix_spawnで専用子を前景起動
    R-->>A: プロセス・準備状態の観測
    R->>L: 認証と応答結果を記録
    A->>L: 完全行を読み取る
    U->>A: 停止または終了
    A->>R: SIGTERM
    A->>A: waitpidで回収し、ログを最終読取り
    A->>A: タイマー、ファイル、ログを閉じる
```

### 状態遷移

```mermaid
stateDiagram-v2
    [*] --> Offline
    Offline --> Starting: 明示開始
    Starting --> RunningUnverified: 子の起動
    RunningUnverified --> ReadyObserved: 受付準備の独立観測
    Starting --> Failed: 起動失敗
    RunningUnverified --> Failed: 異常終了または準備期限
    ReadyObserved --> Failed: 異常終了
    RunningUnverified --> Stopping: 停止要求
    ReadyObserved --> Stopping: 停止要求
    Stopping --> Offline: 終了・回収
    Stopping --> Failed: 停止期限超過
    Failed --> Offline: 子の回収・原因記録
```

`ReadyObserved` の候補根拠は専用設定の起動完了記録と専用リスナーの観測。実際にEAP-TLSが成功したかは試行ごとに判定する。子が動作していてもSwitchの無応答試行をAccess-Rejectに分類しない。停止試験を明確に行うため、異常終了後の再起動は明示操作を第一候補とする。ログローテーションでは旧inodeを最後まで読み、新inodeを別ストリームとして追跡する。設定による大きなファイル走査や読取り停止を制限し、stopイベントを遅らせない。 [FreeRADIUS 3.2.11起動処理](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/radiusd.c) · [固定版linelog](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/linelog)

| 主要インターフェース候補 | 入出力 |
|---|---|
| menu → server `start_server`／`stop_server` | 操作IDと設定参照→受理／拒否。完了は子の監視結果で通知。 |
| server → child | `posix_spawn` に絶対パス、`-f -d <raddb>`、引数配列を渡す。自プロセスが起動した子だけを `waitpid`、シグナルで管理。 |
| result_reader → log/menu `read_results` | ファイルIDとオフセット、上限→検証済み行または部分行・欠測。 |
| FreeRADIUS ↔ hostapd | 既存RADIUSプロトコル。Cアプリは認証要求や応答を生成しない。 |

| 主要データ構造 | 候補フィールド |
|---|---|
| `RadiusConfig` | 絶対パス、設定ルート、結果ログパス、起動・停止上限。 |
| `RadiusProcess` | 所有PID、起動世代、開始時刻、状態、終了コード。 |
| `LogCursor` | デバイス・inode、読取り位置、上限付き部分行、欠測数。 |
| `RadiusResult` | ログ時刻、NAS・ポート、認証と認可の結果、応答種別、理由コード、相関参照。 |

## 6. 状態と時間管理

端末側EAP結果、FreeRADIUS側の身元確認、認可結果、Switchでの方向別転送適用、試験の実受信を個別に保持する。端末のLOGON受理と最新EAP結果も別の観測。RADIUSの結果ログは診断用で、Switchは現行のhostapd／ポート／認証世代と有効な認可を照合する。hostapdのctrl_ifaceから期限・世代を確実に読めない場合は閉鎖し、公開APIでの取得方法を比較する。期限を初めて観測した時点から固定期間を足す方式は、NAS側で経過した時間を取りこぼすため採用候補から外す。再認証で期限を更新するまでは既存の認可期限を伸ばさない。 [STEP 04の判定境界](level0_step04_system_design.md) · [RFC 2865 Session-Timeout](https://www.rfc-editor.org/rfc/rfc2865.html#section-5.27) · [hostapd 2.11公式配布とSession-Timeout処理](https://w1.fi/releases/hostapd-2.11.tar.gz)

| 時間 | 責務・時計 | 暫定値と根拠 |
|---|---|---|
| 証明書有効期限 | 試験CAが `notBefore/notAfter` を発行時に設定。双方のOpenSSLが検証時のゲストUTCを使用。期限の境界と時計ずれを起動・復元時に確認。 | 試験用リーフ7日、CA90日を候補。複数日にまたがるラボ試験と短い運用周期の両立を意図。境界試験は別の試験証明書で行う。 [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) |
| 認証セッション期限 | RADIUSポリシーとhostapdがSession-Timeoutを扱う。Controllerは現行NAS観測を起点に単調時計で保守的に期限を管理し、根拠が取れない場合は許可しない。 | 300 s候補。通常確認を妨げず期限到達も観測可能。終了・再認証の挙動はTermination-Actionの設定を含め比較し、STEP 06で決定。 [RFC 3580](https://www.rfc-editor.org/rfc/rfc3580.html) |
| データパス許可期限 | Controllerが指定しバックエンドが失効させる。各方向の許可は両セッション残時間の短い方と上限の最小値。定期更新は両世代、現在の健全性、期限を再確認した場合のみ。 | 上限3 s、残存1.5 s以下で更新検討。相対タイムアウトは適用遅延の余裕を差し引いて算出し、余裕を見積もれない場合は開かない。OVSの整数秒のhard timeoutは切り下げ、1 s未満では開かない。Aは集合期限、Bはovs-vswitchd生存下のOpenFlow期限。更新方法・停止時の実データパス残留はPoC。 [nftables Netlink](https://docs.kernel.org/netlink/specs/nftables.html) · [OpenFlow仕様](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf) |
| Controller監視周期 | Controllerの単調時計。リンク・プロセスの通知に加えて状態を周期照会。 | 250 ms候補。イベント欠落を補いつつ、3 sの許可期限に対し複数回観測できる。未完了照会の重複投入を避け、負荷下で遅延を測定。 |
| 異常検出時間 | 故障発生→Controllerまたは独立監視が無効と判断した時間。計測起点を故障注入の記録と照合。 | 通知または2周期相当の新鮮な観測欠落を起点に、500 ms程度を生存時の評価候補とする。wpa_ctrlの内部応答期限は別で、応答待ち中も新鮮さの評価を続ける。Controller自身の停止は独立監視が必要。 |
| 遮断完了時間 | 異常検出→対象経路の実遮断を確認した時間。発生→検出と発生→遮断も別に記録。 | 制御面が応答する場合は検出後1 s以内を評価候補。Controller停止では3 sの残存許可上限が設計仮説。ovs-vswitchd停止時のカーネルフローは別途実測し、必要時は独立したNIC閉鎖を試す。 |

認証開始操作から完了を待つUIの期限も別に持つ。30 sを試験初期候補とし、RADIUS再送やEAPフラグメントを観測して調整する。時計変更に影響される証明書時刻と、単調時計の処理期限を混用しない。VM一時停止・復元後は状態を再確認し、認証世代や計測値を持ち越さない案。遮断時間は連続する双方向試験の送受信、カウンタ、pcapから観測間隔込みで算出する。これらは要求への保証値ではなく、STEP 06で試験条件として確定する。 [timerfdのクロック](https://man7.org/linux/man-pages/man2/timerfd_create.2.html) · [STEP 02時刻・観測](level0_step02_network_design.md)

## 7. 暗号プロファイルとOSS互換性

| 項目 | 第一候補・静的に確認したこと | 後続の確認 |
|---|---|---|
| TLS 1.2 | `TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256`（0xC02B、OpenSSL名 `ECDHE-ECDSA-AES128-GCM-SHA256`）。ECDSA P-256、署名のSHA-256、ECDHE P-256、AES-128-GCMを組み合わせる。暗号スイートのSHA-256と証明書・ハンドシェイクの署名方式は個別に確認する。 | homelab OpenSSL 3.5.5の `openssl ciphers -s -V -tls1_2 ECDHE-ECDSA-AES128-GCM-SHA256` で0xC02Bを確認済み。対象ゲストで実ビルドし、ServerHelloのsuite、選択グループ、署名方式と証明書検証を照合。 [RFC 5289](https://www.rfc-editor.org/rfc/rfc5289.html) · [RFC 8422](https://www.rfc-editor.org/rfc/rfc8422.html) |
| FreeRADIUS 3.2.11 | 固定版の `raddb/mods-available/eap` と `src/main/tls.c` で `tls_min_version/tls_max_version`、`cipher_list`、`ecdh_curve`、`sigalgs_list` の設定経路を確認。候補は最小・最大 `1.2`、suiteを上記に限定、`ecdh_curve="prime256v1"`、必要なら `sigalgs_list="ECDSA+SHA256"` の有効性を確認する。 | Ubuntu 22.04の対象OpenSSLと暗号ポリシーで設定の実効値を確認。動的モジュールのリンク先とログ上の交渉結果を照合。 [固定版TLS実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [固定版サンプル](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/eap) |
| wpa_supplicant / hostapd | 公式wpa_supplicant 2.11の `wpa_supplicant/config.c`、`src/crypto/tls_openssl.c` で `openssl_ciphers` とOpenSSL設定経路を確認。候補は上記suite、STEP 03の `phase1` によるTLSバージョン制約、`domain_match`。P-256はまずRADIUS側で制限し、ゲストの候補グループと照合する。hostapdは外部EAPサーバーへの中継。 | AlmaLinux 8ゲストの配布OpenSSLで、正規P-256証明書、名前不一致、異なるsuite・groupの禁止を観測。hostapの構築版は修正状況と有線IPCを確認して決定。 [wpa_supplicant 2.11公式配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [STEP 03認証追加調査](level0_step03_authentication_oss.md) |
| X.509 | 試験用リーフの鍵はP-256、署名はECDSA/SHA-256、用途は端末clientAuth、サーバーserverAuth。CA、SAN、チェーンと登録情報はSTEP 04の候補を踏襲。 | 証明書期限、不正CA、サーバーDNS名、許容された鍵用途、未登録の有効証明書の拒否を別々に検証。 [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) |
| TLS 1.3（独立比較） | `TLS_AES_128_GCM_SHA256` を比較候補とし、P-256グループとECDSA署名方式は別の設定・観測項目とする。TLS 1.2設定に混在させず、検証・失効とセッション再開条件をレビュー。 | 対象hostapビルド、FreeRADIUS/OpenSSL、RFC 9190で求められる検証要件と実際の応答を確認。 [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) · [OpenSSL cipher資料](https://docs.openssl.org/3.5/man1/openssl-ciphers/) |

Cアプリは暗号処理、証明書検証、EAPやRADIUSメッセージ生成を独自に実装しない。上の静的照合とホストでの暗号スイート列挙は、ゲスト間のEAP-TLS相互運用の判定とは分けて記録する。

## 8. 初期化・終了・異常復旧の共通契約

- 設定の検証、ログ初期化、シグナル登録、管理対象のソケット・子を初期化の順序で記録する。どの段階で失敗しても、取得済みのfd、タイマー、子、制御ハンドルを所有者が回収する。Switchは閉鎖の読戻しが完了するまで認証受付を開けない案。
- 通常終了は新しい操作の受付停止、期限内の停止、既存子の回収、取得済み資源の解放、最終結果の記録。子の終了が期限を超えた場合は強制終了や隔離の判断を別の記録にし、他プロセス・他VMのソケットへ操作を広げない。ワーカー待ちでSwitchの閉鎖を遅らせず、強制停止の上限はSTEP 06で定める。
- 制御口断やイベント欠落、認証失効、PID異常、世代食い違いを理由別に記録する。Switchは更新を止め、閉鎖を要求し、応答不明は不明として残す。再接続後は既定拒否と現在のポートを読戻して新世代の認証を待つ。RADIUS単独停止時のみ、有効期限内の既存許可を継続するSTEP 04の候補を評価する。
- Controllerクラッシュ時には通常終了手順が実行されない。期限付きルール、独立監視、アクセスNIC閉鎖のどの組み合わせが必要かを方式ごとに決める。SIGKILL等を用いる故障試験は後続の隔離環境でのみ実施。 [STEP 04異常時設計](level0_step04_system_design.md) · [Linux OVS datapath](https://docs.kernel.org/networking/openvswitch.html)

## 9. ログ・エビデンス

1イベント1レコードの候補はJSON Lines。共通フィールドは実行ID、試行ID、ノード、機能、起動・接続・ポート・認証の該当世代、UTC、ローカル単調時刻、結果、理由、証跡参照。外部文字列は長さ・許容文字を検証してから構造化。構成AではACK・実ルール・カウンタ、BではOVSDB・OpenFlowルール／統計、両者にhostapd、linelog、左右とRADIUS専用リンクのpcapを対応づける。

診断はRADIUS Identifier単体を用いず、NASポート、Calling-Station-Id、世代、関連パケットを組み合わせる。時計差やログ欠落で一意に追えなければ判定不能とする。秘密鍵、共有秘密、EAP鍵素材、生pcapはGitに載せない。ログ書込みがデータパス期限を阻害する場合は上限付きリング等を評価し、欠測数を残す。 [STEP 04採取設計](level0_step04_system_design.md) · [QEMU 10.2.1 filter-dump実装](https://github.com/qemu/qemu/blob/v10.2.1/net/dump.c)

## 10. Makefile・ビルド・試験構成

| 項目 | 構成候補 |
|---|---|
| Makefile | `all`、`supplicant`、`switch`、`radius`、`test-unit`、`test-integration`、`clean` を候補とする。依存生成とビルド出力は `build/` に集約。C11、警告設定、ゲストごとの `pkg-config` と固定prefix。Switchはビルドで利用可能な方式を指定し、実行設定で選択する。利用不可の方式指定なら起動エラーとする。 |
| OSSビルド | 自作と別に固定版・ハッシュ・署名・パッチ・設定・ビルドログを台帳化。wpa_ctrlは採用hostap配布物の公開API用ソースとヘッダを同版で取り込む候補。hostapd・wpa_supplicant・FreeRADIUS・OVSは独立実行ファイル。Aはlibmnlと任意のlibnftnl。BのControllerは公開OVSDB/OpenFlowを使い、内部libovsのABIへ依存しない案。 |
| 実行位置 | AlmaLinux 8とUbuntu系の各対象ゲストでビルドまたは同一ABIのビルド環境で成果物を用意。各ゲストに読み取り専用媒体で投入する設計候補。Makefileの通常ターゲットでダウンロードやシステム設定変更を行わない。 |
| 単体試験 | 設定の欠落・不正値、イベント解析と状態遷移、期限の境界・単調時計の注入、IPC応答欠損と遅着、バックエンド共通契約、ログの部分行・再読取り、子の回収をテスト。OSSイベントは秘匿化済みfixture、バックエンドは偽実装で代替。 |
| 統合試験 | 専用QEMU 4VMで、同じゲスト資源・ケース・観測位置を使いA/B両方式を比較。認証の正／負、正規未登録、未認証・片側・両側、ARP等の双方向遮断、リンク断、Controller・各OSS停止、期限、再接続を区別。データパス送受信による判定と実測時刻を保存。 |
| 実行ゲート | 単体試験はホスト設定変更なしを前提。統合試験は承認済みSTEPに限って実施。VM起動、パッケージ取得、TAP等はSTEP 02の権限・隔離計画に従う。 |

[STEP 02の取得・構築経路](level0_step02_network_design.md) · [STEP 03の依存・版](level0_step03_authentication_oss.md) · [GNU Makeマニュアル](https://www.gnu.org/software/make/manual/make.html)

## 11. 未決事項とレビュー

| 論点 | 関連と決定工程 |
|---|---|
| 両方式の共通操作の型、イベント順序、ワーカー上限、停止時の上限 | FUNC-04・06、L0-T07・10。STEP 06で詳細化し、STEP 09で観測。 |
| 明示開始前の隔離、認証世代とRADIUS相関、期限の出典と実際の更新条件 | SEC-01、OPEN-02・04。STEP 06で仕様化し、STEP 08・09でPoC。 |
| 各時間の候補値、特にController／ovs-vswitchd停止時の残存許可、独立監視の採否 | OPEN-04・06、L0-T10。STEP 06で判定基準、STEP 09で実データパスを試験。 |
| 暗号設定の正確なキー・効果、実ゲストの互換性、採用版・修正・署名・ハッシュ | SEC-03・04。STEP 06で試験条件、STEP 07・08で実測。 |
| A先行の妥当性と最終採用方式 | STEP 06で同一の比較条件を設定。後続の比較とユーザーレビューで決定。 |

Level 3レビュー候補は「認証セッション期限とデータパス許可期限を分ける理由」と「Controller停止時にA/Bでどの観測が必要か」。回答・評価・補足はレビュー後に記録する。STEP 06の着手、構築、本実装は各段階の承認を待つ。
