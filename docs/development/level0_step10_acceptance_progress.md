# STEP 10 — 受入対応の実装と検証

この資料はコミット `85e080c` 時点の記録。最新の連携実装、4VM試験と受入残件は[認証・認可・NAS期限の連携](level0_step10_admission_integration.md)を参照。

[d43b0ceの受入レビュー](level0_step10_implementation_review.md)を基準に、既存の3つのCアプリとSTEP 07〜09の専用ゲストを再利用した。Phase 0の要求、TLS 1.3プロファイル、Linux Bridge＋nftablesの先行方式、OVS Kernel Datapathの保留を継続する。

**受入は保留。** NASの有効期限と同一試行の独立した認可決定を供給する経路が未完成で、Switch Controllerの実行経路では認可を不明として閉鎖する。隔離カーネル試験で使う許可要素は専用テストバイナリが設定する。

## 重点10項目

| 項目 | 今回の実装・証拠 | 残件 |
|---|---|---|
| 1. 認証、認可、転送 | `Session` と `Admission` を分離した。両側の同一世代の認可が有効な間だけリース候補を作る。拒否・不明・旧世代・短い認可期限を単体試験。 | NAS期限と独立認可の信頼できる入力、同一試行の結合、実通信による正対照。 |
| 2. 非同期・世代 | SwitchのSTA要求をポート別ワーカーに移した。実行中または未読結果があれば次の要求を受理せず、主ループ側で世代と観測鮮度を照合する。 | 制御接続・attach、Netlink、Supplicant側は同期処理が残る。eventfd、要求IDと複合世代、遅着したNetlink書込みに対する独立閉鎖は未完成。 |
| 3. OSSライフサイクル | 既存のFreeRADIUS子管理を使い、前景子の停止・回収を単体試験に追加。RADIUS VMでCアプリによる起動と停止、専用UDP/1812の出現と消失を確認。 | Supplicant／SwitchのOSS子ライフサイクルは外部手順。RADIUSの準備状態表示と実リスナーの独立照合は運用側。異常終了・競合・親死シグナルの一連の試験は未検証。 |
| 4. データパス | `dp_stats` で既定dropの3チェーン、ポートごとのローカル入力・転送ルール数、方向別の許可カウンタを取得する。起動とstatusで照合。 | ルール式の完全な比較、dropカウンタ、他のルールとの競合、ダンプ失敗時の実通信、残存テーブルからの復旧自動化。 |
| 5. 構造化ログ | `RLAB_TRIAL_ID` を設定した場合に固定イベントと単調時刻・UTC・世代・数値結果をJSON行で出す。STA結果やOSSログ本文、鍵値を出さない。 | 専用stderrの利用を前提とする。ログ欠測通知、全イベントの記録、A/B別のノードID、NASとRADIUSの試行相関は未完成。 |
| 6. 設定 | [config/step10](../../config/step10)に4VM用のアプリ設定例を追加した。 | 既存のPKIと専用OpenSSL参照を含む最終配置・権限を4VMで検証する。 |
| 7. 起動・終了 | 下記の隔離、閉鎖、順序、復旧を手順化した。 | 4VMの手順全体と復元時の異常系を通した確認。 |
| 8. API、図 | 下記へ新APIと状態の境界を反映した。既存のAPI・端末状態は[実装レビュー](level0_step10_implementation_review.md)を併用する。 | 受入版全APIのタイムアウト・所有権・エラー契約、認可供給側の状態遷移。 |
| 9. ビルド・単体試験 | 独立した2つのローカル出力先で3アプリ・試験をビルドし、5バイナリのバイト一致を確認。 `make test` は両方で終了0。 | 別ホストを含む完全な再現性、UNIT-01〜03の全障害ケース、最終構成のABI・リンク先台帳。 |
| 10. QEMU | 専用Ubuntu SwitchゲストのLinux 6.8.0-151で、vethの隔離名前空間とネイティブAPIを使用。CのSwitch Controllerで認可不明・期限0・転送閉鎖、3チェーン・8ルールを読戻した。専用テストで適用・更新・撤回のACK／読戻し、2.5秒リースで両方向ping各1受信、作成プロセス終了後にリースが切れると両方向受信0。 | 本アプリによる4VMの認証成功から通信許可までの連携は未検証。実Unix Socket断、連続送信で測る遮断時間、Netlink遅着、安全な再起動を残す。 |

検証に使ったローカルの固定入力はwpa_supplicant 2.12制御ソース、libmnl 1.0.5、libnftnl 1.2.6。SwitchゲストではSTEP 07-Bのライブラリディレクトリとhostapd 2.12.1の制御ソースを再利用した。作業資料の確認時点で取得していたカーネル試験ログはローカルの `run-07c-01/step10-kernel-result-01.json`〜`step10-kernel-result-03.json`（03が最終ソース）。ゲストの試験ではルールとカウンタのダンプ、ping、失効後の空集合を照合した。生の機密証跡は外部に登録しない。

役割別のQEMU確認では、AlmaLinuxのSupplicant Aで既存wpa_supplicantへCアプリから接続し、`idle → requested → idle` と未認証時の `probe=blocked` を確認した。RADIUS VMでは `ready-observed → offline` とUDP/1812の終了を確認した。各試行は終了0。RADIUSの認証要求は流しておらず、B側の個別試験と3種同時の認証・転送試験は未実施。ローカル証跡は `run-07c-01/step10-a-result-01.json` と `step10-radius-result-01.json`。最終ソースはSwitchゲストでも3バイナリをビルドし、単体試験と隔離カーネル試験を再実行して終了0を確認した。

## APIと状態

| API | 契約 |
|---|---|
| `observer_open(w, read, context)`／`observer_close(w)` | ワーカーを1個作成・joinする。コールバックとcontextはcloseまで借用し、要求用ソケットはjoin後に閉じる。 |
| `observer_submit(w, generation, begun)` | 0は投入、1は実行中または未読結果。既存要求を上書きしない。 |
| `observer_take(w, result)`／`observation_current(result, generation, now)` | 完了値をコピーして引き取る。世代と観測時間を主ループで確認する。 |
| `policy_lease(sessions, admission, now)` | 0は閉鎖。正値は両端の最短期限に余裕を引き、3秒以内に抑えたリース候補。 |
| `dp_stats(dp, ports, stats)` | 所有済みNetlinkソケットで専用テーブルのチェーン、ルール、カウンタをダンプする。0は照合成功、-1は不一致・欠測等。statsの所有者は呼出元。 |
| `trial_log(role, event, generation, result)` | 固定イベント名と数値を採取する診断用。ログの送信結果は認証・認可の根拠に使わない。 |

```mermaid
flowchart LR
  H[hostapd STA] --> W[ポート別STAワーカー]
  H -->|制御イベント| M[Switch Controller主ループ]
  W -->|世代付き観測| M
  L[rtnetlink] --> M
  A[独立認可とNAS期限] -.->|入力経路は未実装| P[リース判定]
  M -->|認証観測| P
  P --> D[nf_tables・適用と読戻し]
  M --> J[試行ID付き状態ログ]
```

```mermaid
stateDiagram-v2
  [*] --> Closed
  Closed --> Observed: EAPイベントとSTAを照合
  Observed --> Closed: 不明または期限切れ
  Observed --> Applied: 同世代の認可を確認してACKと読戻し
  Applied --> Closed: 監視断・失効・閉鎖操作
  Applied --> Unconfirmed: 読戻し失敗
  Unconfirmed --> Closed: 独立閉鎖と読戻し
```

`Applied` への本番遷移と読戻し不明時の独立閉鎖は受入時に確認する契約。現行実行経路の認可は不明であり、許可要素を作らない。SupplicantとRADIUSの現行状態は既存レビューの状態・操作一覧を参照。

## 専用ゲストでの起動・終了手順

1. 既存ホストとゲスト原本を保持し、作業overlayと役割別読取り専用ISOを用意する。A/B、Switch管理、RADIUSの各経路と、権限を絞った制御ディレクトリを確認する。PKI、RADIUS共有秘密、専用OpenSSLは既存の役割別試験素材を使う。
2. Switch Controllerは専用ゲストまたは名前空間で、アクセスポートを転送可能にする前に起動する。`status` で閉鎖・許可要素なし・3チェーン／8ルールを確認する。既存 `rlab10` が残る場合はエラーとして扱い、アクセスを隔離した状態で所有者、ルール、残存要素を確認する。共有テーブル全体をフラッシュしない。
3. 専用FreeRADIUSをRADIUS Controllerの `start` で起動し、準備ログとゲスト内の待受を照合する。外部hostapdとwpa_supplicantは既存の隔離手順で foreground の専用プロセスとして起動する。Supplicant Controllerで状態を確認後、明示的な `start` を実行する。
4. 終了時はSwitchの `close` と `status` で閉鎖を確認し、各端末を `stop`／`quit` する。保有者が専用wpa_supplicantとhostapdを回収した後、RADIUSの `stop` と待受消失を確認する。読戻しが失敗した場合はアクセスを独立して隔離し、観測不能を記録する。

## 検証の境界

- カーネル試験は専用VMに作成した新規名前空間に限定した。実ホストのネットワーク、標準OpenSSL、カーネルは変更していない。OVS Kernel Datapathの評価保留、FreeRADIUS仮採用時のRFC 9190異常経路・失効情報運用・パッチレビューを維持する。
- 受入には、信頼できる同一試行の認可・期限入力、遅着と監視断の独立閉鎖、完全なルール照合、4VMでの実通信が必要。STEP 11への移行はユーザーレビュー後。
