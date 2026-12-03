# Phase 0 STEP 10 — 実装完成度の確認

確認対象は [コミット 79c98a8](https://github.com/ririmon22/radius-lab/commit/79c98a8526d62411f931ed0fb2039aa803e87edd) の19ファイル。STEP 09の条件付き合格を受けたLinux Bridge＋nftablesの先行実装を、[STEP 06詳細設計](level0_step06_detailed_design.md)および[試験仕様](level0_step06_test_specification.md)と照合した。今回の作業はソースの静的確認、既存ビルド・試験結果の確認、資料更新。Cソースと設定の変更、再ビルド、新規試験、VM操作は行っていない。

**受入判定は保留。** 3アプリの初版のローカルビルドと限定単体試験は実施済み。設計契約と実装の差分、QEMU上の実測、運用手順が残る。STEP 11への移行はレビュー後に判定する。

- **実施済み** — 記載した実装または既存の実測を確認した範囲。
- **未実施** — 試験・作成・操作の実施を確認できず、前回の作業記録でも未実施の項目。
- **実装不足** — 対象の入口や処理はあるが、詳細設計の契約または受入に必要な実装が欠ける項目。
- **判定不能** — 実装や別試験の結果が存在しても、対象構成での適否を決める証拠が不足する項目。

最新の変更と追加実測は[STEP 10受入対応の実装・検証](level0_step10_acceptance_progress.md)を参照。本書は79c98a8時点の記録として保持する。

## 実装と設計の照合

| 対象 | 実施済みの範囲 | 実装不足・判定不能の範囲 |
|---|---|---|
| Supplicant A/B | 共通Cバイナリを設定で分離。開始・停止・状態・送信・結果・終了の操作。wpa_ctrlの要求口とイベント口、EAP成功とSTATUSの照合、認証状態とUDP受信結果の分離。 | 専用wpa_supplicantの起動・回収は外部依存。要求IDと接続世代を結び付ける非同期契約、遅着イベント／応答の棄却、停止後の状態読戻しが不足。既存STEP 08のC診断結果は別バイナリのため、本アプリの試験判定には使わない。 [端末main](../../src/supplicant/main.c) · [UDPプローブ](../../src/supplicant/probe.c) |
| Switch Controller | hostapdのイベントとSTA応答、rtnetlinkのリンク・所属確認、単調時計とセッション無効化。libmnl／libnftnlによるbridge familyの既定drop、期限付き集合の操作、ACK照合、集合と残存期限の読戻しを実装。メニューは状態・閉鎖・再同期・終了。 | hostapdの起動・回収は外部依存。STEP 09の独立したローカル認可入力に相当する処理は未実装。現行 `policy_lease` は両端のNAS観測に基づく `accepted`、鮮度、期限を評価する。認証と独立した認可の分離、およびRADIUS判定とNAS・試行の対応は受入課題。方式共通の `DpOps`、静的ルールとカウンタの読戻し、失効時の独立閉鎖、残存テーブルがある場合の安全な再起動手順が不足。設定値 `radius_session_seconds=300` は実際のRADIUS属性・NAS期限を照合しない。受信したEAPイベントとSTA状態が同一試行であること、監視喪失・終了・強制停止後の実遮断は判定不能。 [Switch main](../../src/switch/main.c) · [nft実装](../../src/switch/datapath_nft.c) · [期限ロジック](../../src/switch/policy.c) |
| RADIUS Controller | 設定したFreeRADIUSを前景子として起動・停止し、起動ログを監視。固定書式の構造化ログから登録許可、登録拒否、EAP完了、不明行を集計。 | 準備表示は起動ログに基づき、専用UDP待受の実確認が不足。子の起動世代・NAS・認証試行・転送結果の対応は集計に含まれない。ログ回転時の欠測、待機期限、PID・fd回収は本アプリの試験記録がなく判定不能。 [RADIUS main](../../src/radius/main.c) · [結果読取り](../../src/radius/results.c) |
| 共通処理 | 固定キーの設定読込み、`poll`・単調時計、子プロセス管理、ローカル制御APIのラッパー。 | 設計の `Rc`、型付き `Event`、`RequestId`、boot/backend/port/authの複合世代、ワーカーとeventfdの契約、有界の構造化ログが不足。同期ソケット要求と各mainのループを使用。子起動は設計案の `posix_spawn` に対して `fork`／`execv` と親死シグナルを使用している。差分の採否は受入レビューで決める。 [共通処理](../../src/common/app.c) · [制御API](../../src/common/control.c) |

### 実装上の境界

Switchの `rlab10` はブリッジ・フックに既定dropのチェーンを作る。適用対象は専用Switchゲストまたは承認済みの隔離名前空間に限定する。既存テーブルがある場合の起動は排他的な作成のエラーとなる。停止する設計は許可集合の撤回を試み、テーブルを残す。再起動時には実ルール・残存リース・隔離を確認する復旧手順が必要。コードレビューから3秒のリース設定上限は読み取れるが、実通信の遮断時間はこの実装で未測定。 [データパス実装](../../src/switch/datapath_nft.c)

## ビルド・試験と成果物の状態

| 項目 | 判定 | 根拠と範囲 |
|---|---|---|
| ローカルビルド | 実施済み | 既存の作業記録とコミット本文に3バイナリのビルド成功が残る。`/tmp/rlab10-build` に `supplicant`、`switch_controller`、`radius_controller`、`unit`、`kernel_lease` が存在。wpa_supplicant 2.12の制御API、libmnl 1.0.5、libnftnl 1.2.6を使用した既存結果を採用。 |
| 受入ビルド・再現性（CONFIG-01） | 未実施／判定不能 | ゲストごとのビルド、固定入力・オプション・実リンク先の証跡、独立クリーンビルド間の比較は未実施。ローカルバイナリの存在だけでは互換性・再現性を判定できない。 |
| 単体試験 | 実施済みの部分あり／受入判定不能 | `make test` の既存実行は通過。正常設定と重複拒否、完全一致のパーサー、セッションの鮮度・期限と無効化、RADIUS決定行の分類を確認。UNIT-01の操作競合・遅着、UNIT-02の返信逆順と部分適用失敗、UNIT-03の子・ログ資源障害は未実施。各試験ID全体の合格は未判定。 [単体試験](../../tests/step10/unit.c) |
| カーネル試験・QEMUでの3アプリ確認 | 未実施 | `kernel_lease` はコンパイル済み。実カーネルの適用・更新・撤回・期限切れ、4VMの起動・認証・転送・復旧は未実施。STEP 07〜09の環境とPoC結果は再利用できる。 [カーネル試験](../../tests/step10/kernel_lease.c) · [STEP 09の証跡](level0_step09_datapath_poc.md) |
| 設定テンプレート | 未実施 | 3アプリが要求するキーはソースに定義済み。STEP 10用の設定テンプレート、VMごとの接続先・権限・依存条件を検証した配置例は未作成。 |
| 起動・終了手順 | 未実施 | STEP 09のPoC手順と各アプリの操作名は存在。3アプリとOSSを組み合わせた隔離、初期閉鎖、起動順、終了、残存テーブル確認、復旧を含む手順は未作成。 |
| API一覧 | 実装不足 | 既存の詳細設計は契約案、Cヘッダーは現シグネチャ。本書に主要APIの照合を追加した。全APIの型、戻り値、所有権、期限、障害動作を照合した受入用一覧は未完成。 |
| ソフトウェア構成図・状態遷移図 | 実装不足 | 既存設計図とSTEP 09のPoC図は参照資産。本書の下図は79c98a8の確認用抜粋。3アプリの全状態、エラー・終了・復旧経路を含む実装準拠図は未完成。 |

### 現行設定と操作

| アプリ | 設定キー | 操作 |
|---|---|---|
| supplicant | `control`、`interface`、`local`、`peer`、`port` | `start`、`stop`、`status`、`send`、`result`、`quit` |
| switch_controller | `bridge`、`port_a`、`port_b`、`mac_a`、`mac_b`、`control_a`、`control_b`、`radius_session_seconds` | `status`、`close`、`resync`、`quit` |
| radius_controller | `radiusd`、`raddb`、`results` | `start`、`stop`、`status`、`result`、`quit` |

各アプリは設定ファイルのパスを1引数で受け取る。Makefileは `HOSTAP_SRC`、`BUILD` とpkg-configから解決するlibmnl／libnftnlを使う。

### 主要APIの確認用抜粋

| 境界 | 現在のAPI |
|---|---|
| 共通設定・プロセス | `config_load(path, settings, count)`、`child_start(child, argv)`、`child_status(child)`、`child_stop(child)` |
| hostap制御 | `control_open(ctrl, path)`、`control_request(ctrl, name, reply, capacity)`、`control_event(ctrl, reply, capacity)`、`control_close(ctrl)` |
| Supplicant試験通信 | `probe_open(p, interface, local, peer, port)`、`probe_reset(p)`、`probe_send(p)`、`probe_read(p, authenticated)` |
| Switchリンク・データパス | `links_open(links)`、`links_changed(links)`、`link_verified(port, bridge)`、`links_close(links)`、`dp_open(dp, ports)`、`dp_apply(dp, lease_ms)`、`dp_read(dp, remaining_ms)`、`dp_close(dp)` |
| RADIUS観測 | `results_open(r, path)`、`results_poll(r, path)`、`results_line(r, line)` |

```mermaid
flowchart LR
  S["Supplicant A/B（共通C）"] -->|"wpa_ctrl"| W["外部 wpa_supplicant"]
  S -->|"UDP試験通信"| B["Linux Bridge"]
  C["Switch Controller（C）"] -->|"wpa_ctrl / STA"| H["外部 hostapd"]
  C -->|"rtnetlink"| B
  C -->|"libmnl / libnftnl"| F["nf_tables"]
  R["RADIUS Controller（C）"] -->|"子プロセス管理"| D["FreeRADIUS"]
  D -->|"構造化ログ"| R
  H <-->|"EAP / RADIUS UDP"| D
```

```mermaid
stateDiagram-v2
  state "Supplicant認証（抜粋）" as Supp {
    [*] --> IDLE
    IDLE --> REQUESTED: 開始要求受理
    REQUESTED --> SUCCESS: EAP成功かつSTATUS一致
    REQUESTED --> UNKNOWN: 失敗または期限切れ
    SUCCESS --> UNKNOWN: 失敗・状態不一致・期限切れ
    SUCCESS --> IDLE: 停止
    UNKNOWN --> REQUESTED: 明示開始
  }
```

## 重点10項目の受入残作業

実装状況はコード照合、検証状況は既存の実行記録に基づく。下表の受入条件は既存設計・試験仕様の確認点を作業単位にまとめたもの。承認済み要求と閾値の扱いは元の仕様に従う。

| # / 項目 | 現行実装・既存の検証 | 残作業と受入証跡 |
|---|---|---|
| 1. 認証・認可・転送制御 | **一部実装済み・未検証。** `switch/main.c` はEAPイベントとSTAを照合し、`policy_lease` は両端の観測と期限を評価する。単体試験で期限計算を確認済み。独立した認可結果の入力は未実装。 | 認証観測、現セッションの認可判断、カーネル適用・読戻し、実通信を別状態で扱う。両端認証成功でも片端の認可拒否・不明・期限切れで転送しないことを、適用結果と送受信で立証する（FUNC-03／04、SEC-01、TLS-05、SW-01／06）。 |
| 2. 非同期処理・状態・世代 | **一部実装済み。** `control.c` は要求と通知でソケットを分ける。上下限・無効化の単体試験を確認済み。IPC要求とNetlink待ちは同期。世代無効化の試験は実際の応答遅着を発生させていない。 | 要求IDとboot／backend／port／auth世代、期限、有界キューを結び付ける。失効で未送信の許可を破棄し、送信済み操作は閉鎖操作と読戻しで収束させる。ACK遅着・逆順、切断、キュー満杯、片方向だけの適用で、旧状態が再適用されず閉鎖不能時は独立閉鎖へ進むことを確認する（UNIT-01／02、SW-03／04／06／08）。 |
| 3. OSSプロセスのライフサイクル | **一部実装済み・未検証。** FreeRADIUSは子として管理し準備をログで観測する。wpa_supplicant・hostapdは既存プロセスへ接続する。 | 役割別に子の所有者と停止順を確定する。専用リスナーと準備ログを照合し、起動失敗、起動期限、SIGTERMと回収、親停止、外部プロセスを巻き込まないことを確認する。管理方式が設計と異なる場合は差分をレビューする（UNIT-03、SW-02／03／08）。 |
| 4. データパスの状態取得 | **一部実装済み・実カーネル未検証。** `dp_read` の出力は単一許可要素の残存期限。作成バッチのACK検査と要素の読戻しを実装済み。 | テーブル、チェーン、両方向のルール・カウンタ、許可要素、観測時刻を同じ試行で採る。初期状態と残存テーブル、ACK欠落・不完全ダンプを別に扱い、読戻し不明時の独立閉鎖を確認する（SW-01／03／04／07）。 |
| 5. 構造化ログ・試行ID | **一部実装済み。** `results_line` の判定分類は単体試験済み。UDPプローブの世代・連番はプローブ内の識別に使われる。VM間共通の試行IDやNAS／子世代との相関は未実装。 | 試行ID、役割・ポート、要求ID・世代、単調時刻と相関用UTC、イベント種別・判定・理由を関連付ける。欠測、過長行、ログ回転、旧inode、詰まりを試験し、異なる試行の判定を混ぜないことと鍵素材を出さないことを確認する（UNIT-03、E1〜E4）。 |
| 6. 設定テンプレート | **未作成。** 現行キーとSTEP 07〜09の設定資産は再利用できる。 | A/B別、Switch、RADIUSのテンプレートと必須キー・権限を整備する。秘密は参照先だけを記し、専用管理経路、役割別ソケット、ポートとMAC、期限の根拠を照合する。不正・重複・欠落キーと誤配線を拒否する（CONFIG-01、UNIT-01）。 |
| 7. 起動・終了手順 | **未作成・未検証。** 現行メニューとSTEP 09のPoC手順を再利用できる。 | 隔離の確認、初期閉鎖の読戻し、OSSと監視の準備、認証、終了時の新規受付停止・閉鎖・子回収、異常後の残存ルール確認を手順化する。正常停止と異常復旧を別試行にし、旧許可の復元なしを確認する（SW-02／03／08）。 |
| 8. API一覧・構成図・状態遷移図 | **一部作成済み。** 上のAPI・図は現行コードの抜粋。 | 採否確定後の各APIの型・戻り値・所有権・期限・失敗処理、各役割の構成図と独立状態の遷移を更新する。起動・失効・異常・終了・復旧までコードと試験IDに対応付ける。 |
| 9. ビルド・単体試験 | **ローカルビルドと限定単体試験は検証済み。受入範囲は未検証。** | 固定ソース・ABI・オプションとVM別の実リンク先を記録し、独立クリーンビルドを比較する。既存の `make test` を再利用し、メニュー・遅着・部分適用・子とログ資源の不足ケースを追加する（CONFIG-01、UNIT-01〜03）。 |
| 10. QEMU動作確認 | **未実施。** `kernel_lease` のビルドとSTEP 09の別PoCを確認済み。 | 隔離カーネルの適用・更新・撤回・読戻しを先に検証する。現テストは900 msの要素を残して終了するため、期限後の読戻しと実送受信の観測を試験手順に加える。その後4VMで3アプリを実行し、ルールとカウンタ、pcap、実送受信、RADIUS判定を相関する（SW-01〜04／06〜08、NET-02／03）。 |

### 実施順と判定

1. **閉鎖と期限の契約**（1・2・4）を先に確定する。認証開始時刻と実際のNAS期限を結び付け、取得不能なら閉鎖する。遅着と監視断への対処が定まるまで、許可を伴う統合試験の受入は保留する。
2. **運用と観測**（3・5〜8）は閉鎖契約と並行して整理できる。テンプレートと起動・終了手順はカーネル試験前に確認し、API一覧と図は実装差分の決定後に更新する。
3. **受入試験**（9・10）は不足する単体試験から隔離カーネル、4VMの順に進める。4VMでの遮断時間は時計差の影響を記録し、実stream断でcarrierが維持される場合をQMPの論理リンク操作と分ける。記録の不足は判定不能として扱う。

### 安全上の保留

- **既存の保留を継続する。** Netfilterの変更とカーネル試験は承認済みの隔離ゲスト・名前空間に限定する。ホストの既存ネットワーク・Kernel・標準OpenSSLを変更しない。STEP 10のQEMU・カーネル試験は中断時に未着手で、実行環境の権限拒否により失敗した記録はない。OVS Kernel Datapathは脆弱性評価の既存ゲートに従い使用保留。FreeRADIUS限定改修の保護された失敗通知、安全性レビュー、失効情報の配布運用も未解決のままとする。 [STEP 07-C](level0_step07c_radius_feasibility.md) · [STEP 09](level0_step09_datapath_poc.md)

ホスト上の実ネットワークや共有データパスを使う試行は実施対象外。隔離環境で必要な権限を得られない場合は、該当の試験ID、未実施理由、再開条件を記録する。比較候補のOVSでの試験結果や安全性を、Linux Bridge方式の結果から推定しない。

**STEP 10の受入は保留。** 今回は受入残作業と証跡の確認点を整理した。受入に必要な実測を取得した後、STEP 11への移行可否はユーザーレビューで決める。
