# STEP 10 認証・認可・NAS期限の連携

製品用Cアプリを組み合わせた後続試験は[最終受入の確認](level0_step10_final_acceptance.md)を参照。

基準は `194d462` と `85e080c`。[受入対応の実装と検証](level0_step10_acceptance_progress.md)の既存証跡を継続利用する。Linux Bridge＋nftables、FreeRADIUS 3.2.11＋STEP 07-C限定改修、承認済みEAP-TLS 1.3プロファイルを使用した。STEP 10全体の受入は保留。

## 実装と信頼境界

- FreeRADIUSの[post-auth設定例](../../config/step10/radius-admission-post-auth.conf.example)は、EAP-TLS・既存登録判定を経た応答に対して、NAS識別子と検証済み端末証明書のCNの組を使う接続ポリシーを評価する。独立した認可を `Filter-Id`、NASの有効期間を `Session-Timeout` に設定する。初期値は300秒、`Termination-Action` は `Default`。[RFC 2865 §5.11、§5.27、§5.29](https://www.rfc-editor.org/rfc/rfc2865)
- 固定版[hostapd 2.12.1の限定パッチ](../../patches/step10/hostapd-2.12.1-radius-admission.patch)は、既存の応答検証後に同一Access-Acceptから属性を取得する。認証済みフラグがあり、有効なNAS期限が残る場合に、ローカルの `STA` 応答で試行識別子・残り時間・認可結果を一組で返す。期限は1〜300秒。それぞれの属性は単一値を要求し、Termination-Action省略時も規格既定値を使用する。新規試行やLOGOFFで証拠を消去する。ランダムな試行識別子と鍵素材は通常ログに出力しない。[公式固定版](https://w1.fi/releases/hostapd-2.12.1.tar.gz)
- `nas_parse(reply, mac, out)` は端末MAC、認証済みフラグと拡張行を検証し、解析結果を呼出元所有の構造体に格納する。ワーカーは既存の容量制限と世代管理を使って値を渡す。`session_observe` は初回のidle観測を要求し、以前の識別子を再利用せず、観測開始時刻から算出した期限を延長しない。制御ソケットの差し替え、欠測、古い観測、認可拒否、期限到達ではリース候補を取り消す。
- `policy_lease` は両側の現在の認証・認可・鮮度を照合し、最短期限から安全余裕を引いた最大3秒のリースを返す。Netlink経由の適用・読戻し後に転送適用を観測する。実通信の成否は独立した証跡で記録する。

```mermaid
flowchart LR
  A[A/B wpa_supplicant] -->|EAPOL| H[hostapd]
  H -->|RADIUS/UDP| R[FreeRADIUS]
  R -->|検証対象のAccess-Acceptと属性| H
  H -->|ローカルSTA応答| S[Switch Controller]
  S -->|認可・期限・世代の照合| N[nftables許可リース]
  N --> B[Linux Bridge]
```

```mermaid
stateDiagram-v2
  [*] --> Closed
  Closed --> Candidate: 両端の現世代の認証・認可・期限が有効
  Candidate --> Applied: カーネル適用と読戻しが成功
  Candidate --> Closed: エラーまたは証拠不足
  Applied --> Closed: LOGOFF・欠測・拒否・期限
```

## 試験結果

STEP 07-Cの隔離済み4VMとSTEP 08〜09のC診断端末を再利用した。本番用C Switch Controller、限定改修hostapd、専用起動手順のFreeRADIUSを組み合わせた。既存の役割別QEMU試験と隔離カーネル試験は受入進捗資料を参照。今回のゲストビルドと単体試験、ローカルの3アプリビルドと `make test` は終了0。単体試験で異常属性、拒否、期限の延長抑止、失効済み識別子の再適用防止を確認した。FreeRADIUSは設定検査と専用UDP/1812待受を確認した。

| 試行 | 観測結果 |
|---|---|
| `admallow01` | 当初は両方向ping不達。Aのみ成功時は閉鎖・リース0。A/Bの独立したEAP-TLS 1.3と両方の認可成功後、読戻しは適用済み、一般転送ルールのパケットカウンタは両方向とも各4増加し、pingは各1受信。AのLOGOFF後は閉鎖・両方向不達。 |
| `admdeny01` | 両端とも認証成功、A認可allow・B認可deny、閉鎖・リース0。一般転送カウンタの増加0、両方向ping不達。 |
| `admexpire01` | 試験用のNAS期限を30秒に短縮。許可中は両方向pingを各1受信し、一般転送カウンタは両方向とも各4増加。LOGOFFを送らず31秒待機した後、両端の有効状態が消え、閉鎖・リース0・両方向ping不達。遮断所要時間の上限測定は未実施。 |

全試行の後処理は成功。filter-dumpのUDP試験マーカーは許可中だけ対向アクセスリンクで両方向各1件を観測し、初期・拒否・LOGOFF後・期限後は送信元側だけで観測した。RADIUSリンクで該当マーカーは0件。証跡は専用ディレクトリの `run-07c-01/step10-adm{allow,deny,expire}01.json` と `step10-adm-switch-build-result-02.json`。pcapとゲスト内実設定はローカル保管。ゲストの改修hostapdのSHA-256は `6c1a9ed3eade9097ad3d3eade398470af2fc65bd2788722d7fac84977d0ae1f4`。

再実行は既存の署名確認済みSTEP 07-B入力と読取り専用ロールISOを用いる。Switchゲストで `tests/step10/build_nas.sh`、RADIUSゲストで `tests/step10/start_admission_radius.sh` を使う。対象ロールは既存STEP 09手順と同じ専用4VM。ホスト側の `python3 tests/step10/admission_trial.py RUN LABEL allow|deny-b|expire` は試行ごとに新規ラベルを使う。既存の専用Bridgeとテーブルがある場合は停止する。試験後はアクセスポートを外して専用テーブルとプロセスを片付ける。

## 受入対象10項目

| # | 進捗 | 受入残件 |
|---|---|---|
| 1 | 認証・独立認可・NAS期限・転送の連携を実装し4VMで検証 | 300秒の連続送信による期限境界と遮断時間の測定 |
| 2 | 世代・識別子・期限延長抑止を単体検証 | 制御接続やNetlinkの同期処理、遅着ACKで状態が不明な場合の独立遮断 |
| 3 | 既存のRADIUS子管理と役割別証跡を継続 | Supplicantとhostapdの監督統合、親子異常停止時の検証 |
| 4 | 方向別カウンタ・適用読戻し・実通信を照合 | ルール式や競合ルールの完全照合、ダンプ失敗時の実通信 |
| 5 | 試行ラベルでSwitch・NAS・RADIUS・pcapの証跡を照合 | 全アプリ共通の構造化相関、欠測通知 |
| 6 | post-auth設定例を追加しゲストで設定検査 | 3製品アプリ一式の最終配置と権限検証 |
| 7 | 4VM検証手順で閉鎖確認後の接続と後処理を確認 | 製品手順全体、異常停止・復元時の復旧 |
| 8 | NAS境界・API・構成図と状態遷移を追記 | 全APIの所有権・タイムアウト・エラー契約の差分解消 |
| 9 | 3アプリのビルドと単体試験を実施 | 最終版の別環境再現性、未実施の障害系単体試験 |
| 10 | C Switchによる4VM連携の正・負対照と期限を検証 | 3製品アプリ同時稼働、carrier維持を伴う実Unix Socket断、遅着・監視断時の連続送信検証 |

専用ゲストと既存ホスト側のQMP・シリアル操作に試験を限定した。既存のRFC 9190、失効情報運用、OVS比較の保留も継続する。STEP 11への移行にはSTEP 10の受入レビューを要する。
