# RADIUS：集中認証・認可情報搬送
一次資料：[RFC2865](https://www.rfc-editor.org/rfc/rfc2865.html) §§3–5、[RFC3579](https://datatracker.ietf.org/doc/html/rfc3579) §3（Informational、5080による更新あり）。2026-12-04閲覧。属性単位の全規範語監査は未完。
| ID | 規格要求・仕組み | 提供機能 | 条件・境界 | 根拠 |
|---|---|---|---|---|
| R01 | Access-Request | 認証要求搬送 | NASからサーバー | [2865 §4.1](https://www.rfc-editor.org/rfc/rfc2865.html#section-4.1) D |
| R02 | Access-Accept | 許可情報・設定情報の通知 | NASが適用する | [§4.2](https://www.rfc-editor.org/rfc/rfc2865.html#section-4.2) D |
| R03 | Access-Reject | 拒否情報の通知 | ポート制御はNAS側 | [§4.3](https://www.rfc-editor.org/rfc/rfc2865.html#section-4.3) D |
| R04 | Access-Challenge | 多段認証の継続 | 使用方式に依存 | [§4.4](https://www.rfc-editor.org/rfc/rfc2865.html#section-4.4) D |
| R05 | Filter-Id | フィルター指定 | ポリシー内容・強制はNAS側 | [§5.11](https://www.rfc-editor.org/rfc/rfc2865.html#section-5.11) D |
| R06 | State | 認証状態の継続 | サーバーが付与する場合 | [§5.24](https://www.rfc-editor.org/rfc/rfc2865.html#section-5.24) D/Cnd |
| R07 | Session-Timeout | セッション時間制限 | 属性を使用する場合 | [§5.27](https://www.rfc-editor.org/rfc/rfc2865.html#section-5.27) D |
| R08 | Termination-Action | 終了時動作指定 | 属性を使用する場合 | [§5.29](https://www.rfc-editor.org/rfc/rfc2865.html#section-5.29) D |
| R09 | EAP-Message | EAPの外部サーバー搬送 | EAP対応NAS/サーバー | [3579 §3.1](https://datatracker.ietf.org/doc/html/rfc3579#section-3.1) D |
| R10 | Message-Authenticator | EAP搬送時のメッセージ認証 | EAP含有パケットでの規定。全通信の暗号化ではない | [3579 §3.2](https://datatracker.ietf.org/doc/html/rfc3579#section-3.2) Cnd |
| R11 | NAS関連属性 | 接続元・ポート情報の通知 | 属性と信頼境界に依存 | 2865 §5 D |
| R12 | Response Authenticator | RADIUS応答認証 | 古典RADIUSの暗号上の限界あり | 2865 §3 D |

登録DB、運用中失効反映期限、停止中の既存通信維持、管理経路の分離は、この一覧から自動的には要求されない。
