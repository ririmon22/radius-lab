# RADIUS・EAP-TLS関連RFCの要求・提供機能
2026-12-04。RFC Editor/IETF本文を参照。M=必須、R=推奨、O=任意、X=禁止、C=条件付き、D=定義。文書のStandards Track/Informationalと個々の規範語を区別する。全更新・errataの監査ではない。

## EAP-TLS 1.3
出典 [RFC9190](https://www.rfc-editor.org/rfc/rfc9190.html) Standards Track。
| ID | 節 | 要求要約 | 提供機能 | 区分 |
|---|---|---|---|---|
| ET01 | 2.1.1 | サーバー証明書認証、Peer証明書認証推奨 | 相手認証 | M/R |
| ET02 | 2.1.1 | 一時鍵交換によるフルハンドシェイク | 前方秘匿性 | D |
| ET03 | 2.1.1 | 再開以外のPSK認証禁止 | 認証方式制約 | X |
| ET04 | 2.1,2.1.1 | Early Data・post-handshake認証禁止、KeyUpdate送信非推奨 | TLS利用制限 | X/R |
| ET05 | 2.5 | Client Finished検証と最終ハンドシェイク送信後に保護成功通知、以降EAP要求を送らない | 認証結果保護 | M |
| ET06 | 2.3 | TLS exporterによる規定の鍵素材・Method-Id導出、MSK/EMSK各64 octet、Session-Id 65 octet | 認証鍵素材とセッション識別 | M |
| ET07 | 5.4 | 信頼アンカー以外の証明書チェーンの失効確認 | 資格情報有効性管理 | M |
| ET08 | 5.4 | サーバーのOCSP stapling実装、利用推奨、Peerが認証前に確認手段を持たない場合の認証後確認対応 | 失効情報取得 | M/R/C |
| ET09 | 5.6 | 認可・会計は認証済み情報に基づく | 信頼できる認可 | M |
| ET10 | 5.7 | 再開用の認可情報を安全に保持・取得、取得不能時は再開禁止 | 認証状態再利用制御 | M/C |
| ET11 | 2.1.2,5.7 | 再開ticket発行・保存期間の上限7日 | 認証情報寿命管理 | M/C |
| ET12 | 5.7 | 認可等に影響する情報の変更時は再評価 | 権限更新 | M/C |
| ET13 | 2.1.1 | 保護成功通知以外のapplication dataは使用しない | 認証プロトコル用途限定 | D |
証明書検証詳細（5.2–5.3）、暗号能力（2.4）、プライバシー（2.1.8,5.8）、終了（2.1.4）は追加逐条照合対象。IEEE802.1Xの相互認証要求を採用する場合はPeer認証を選択する。任意のアテステーションデータの搬送機能をET13から導出しない。

## RADIUS
出典 [RFC2865](https://www.rfc-editor.org/rfc/rfc2865.html)、[RFC3579](https://datatracker.ietf.org/doc/html/rfc3579)、[RFC3580](https://www.rfc-editor.org/rfc/rfc3580.html)、[RFC5080](https://www.rfc-editor.org/info/rfc5080/)。3579/3580はInformational。5080は2865/3579等の更新。
| ID | 節 | 要求・仕組み | 提供機能 | 区分 |
|---|---|---|---|---|
| RD01 | 2865 4.1–4.4 | Request/Accept/Reject/Challenge | 集中認証要求・結果・継続情報搬送 | D |
| RD02 | 2865 5.11 | Filter-Id | フィルタ指定 | D/C |
| RD03 | 2865 5.24 | State | 認証状態継続 | D/C |
| RD04 | 2865 5.27,5.29;3580 3.17,3.19 | Acceptの期限属性と終了/再認証指定、Challengeの場合の応答待ち | セッション制御 | D/C |
| RD05 | 3579 3.1 | EAP-MessageによるEAP搬送 | 外部EAP認証連携 | D |
| RD06 | 3579 3.1–3.2 | EAP含有パケットのMessage-Authenticator付与と検証、不一致破棄 | 制御通信の認証・完全性 | M/C |
| RD07 | 3579 3.1 | 必要なMessage-Authenticator欠落時の破棄推奨 | 不正通信排除 | R/C、後続更新も確認 |
| RD08 | 3579 3.3 | EAP-Message/Message-AuthenticatorをAccounting-Requestに含めない | メッセージ用途制約 | X |
| RD09 | 5080 2.2.2 | Request重複検出と応答キャッシュ、処理済み応答再送、処理中重複破棄 | 重複認証処理防止 | M |
| RD10 | 5080 2.2.2 | キャッシュ保持5～30秒推奨、不正Message-Authenticatorはキャッシュに影響させない | 認証状態の保護 | R/M |
| RD11 | 5080 2.2.2 | 同一送信元IP/UDPポートで応答またはtimeoutまでIdentifier再利用禁止 | 要求応答相関 | M |
| RD12 | 3579 4.3.2 | IPsec ESPによる経路保護推奨 | 認証経路保護 | R、古典UDP自体の機密性ではない |
RADIUSが通知する許可とNASが強制する通信許可を区別する。接続ポリシーの具体的内容、サーバー停止時の通信維持・遮断、稼働中失効反映期限はシステム要求。

## 関連RFCの追加照合台帳
| RFC | 参照節 | 提供機能候補 | 照合状態 |
|---|---|---|---|
| [3748](https://www.rfc-editor.org/info/rfc3748/) | 2–5,7 | 認証方式の共通搬送・状態・セキュリティ特性 | 本文所在確認、逐条未了 |
| [5247](https://www.rfc-editor.org/rfc/rfc5247.html) | 1.4,1.6,3 | EAP鍵階層・配送境界・寿命 | 鍵階層図確認、規範語詳細未了 |
| [5280](https://www.rfc-editor.org/info/rfc5280/) | 4–6 | 証明書形式・CRL・パス検証 | 本文所在確認、逐条未了 |
| [6960](https://www.rfc-editor.org/info/rfc6960/) | 2,4 | オンライン失効情報と応答検証 | 本文所在確認、逐条未了 |
追加対象：5216、TLS基準版・更新、2548、7268、RADIUS経路保護の選択肢と最新更新。採用機能の決定と検証項目作成は行わない。
