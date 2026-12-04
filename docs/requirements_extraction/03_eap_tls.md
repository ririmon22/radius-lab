# EAP-TLS 1.3：認証・鍵導出
一次資料：[RFC9190本文](https://www.rfc-editor.org/rfc/rfc9190.html)（2026-12-04閲覧）。RFC5216を更新する基準版。後続更新・errataは別監査。
| ID | 規格要求・仕組み | 提供機能 | 適用条件・境界 | 根拠 |
|---|---|---|---|---|
| T01 | サーバー証明書認証を必須、Peer証明書認証を推奨 | サーバー認証・相互認証 | 相互認証を選択する場合に双方認証 | [§2.1.1](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.1.1) A M/R |
| T02 | フルハンドシェイクの一時鍵共有 | 前方秘匿性 | TLS1.3の規定手順 | §2.1.1 A D |
| T03 | 保護された成功通知 | TLS認証成功とEAP結果の結合 | 成功通知後のEAP処理規定に従う | [§2.5](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.5) A M |
| T04 | 証明書等の相手識別検証 | 認証相手の確認 | 信頼アンカーと識別ポリシーに依存 | §2.2, §5.2–5.3 C/U |
| T05 | 規定exporterによる鍵階層 | MSK・EMSK・Session-Id生成 | EAPセッション単位。端末間共通鍵を意味しない | [§2.3](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.3) C/U |
| T06 | 暗号パラメータ交渉・適合要求 | 暗号方式の合意 | 必須実装能力と選択値を区別 | §2.4 C/U |
| T07 | 信頼アンカー以外の失効確認 | 無効化された資格情報の検出 | OCSP等の方式・接続条件に依存 | [§5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.4) A M/Cnd |
| T08 | 認証済み情報を認可・会計に使用 | 認証情報に基づく権限判定 | 外側Identityだけを根拠にしない | [§5.6](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.6) A M |
| T09 | 再開時も認可ポリシーを適用、必要情報を安全に取得 | 安全なセッション再開 | 再開を使用する場合。情報取得不能なら再開しない | [§5.7](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.7) A M/Cnd |
| T10 | 恒久識別子を平文Identityで送らない | 認証時の識別情報保護 | TLS1.3対応Peer。通信メタデータ全体の秘匿ではない | §2.1.8, §5.8 A M |
| T11 | Early Dataとpost-handshake認証を禁止 | EAP-TLS固有のTLS利用制限 | TLS1.3 | §2.1 A M |
| T12 | EAP内でTLSメッセージを断片化 | 大容量認証メッセージ搬送 | 断片化条件と処理詳細の監査待ち | §2.1.9 C/U |

通常のEAP-TLS 1.3は任意アプリケーションデータ用トンネルではない。Remote Attestation等の任意データ交換は別方式・拡張として評価する。
