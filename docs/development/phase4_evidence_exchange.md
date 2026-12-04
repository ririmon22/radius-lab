# Phase 4 模擬Evidence交換の実装状況

対象は SYS-004、SYS-005。既存の署名・検証を再利用し、TEAPトンネルへ渡す可変長レコードを追加した。Evidenceの値と署名鍵は模擬試験用であり、実機の健全性を保証する用途には適用しない。

## 検証済みの境界

| メッセージ | ペイロード | 受理条件 |
|---|---|---|
| Challenge | 版1 octet、種別1 octet、端末ID16 octet、Session-Id65 octet、Nonce32 octet | 端末のローカルID及び接続済みTLSから独立に取得したSession-Idと一致。固定長、版、種別を照合。 |
| Response | 版1 octet、種別1 octet、測定値32 octet、署名長1 octet、P-256署名1〜72 octet | 一回限りのサーバー側Challenge、期限、登録済み公開鍵及びReference Valueを照合。構文不正または署名拒否でもChallengeを消費。 |

BIOペアを使った相互認証済みOpenSSL TLS 1.3で、両側が別々に取得したTEAP Session-Idを使ってレコードを送受信した。正常な測定値を受理し、正しく署名された別の測定値を拒否した。単体試験では別端末、別セッション、切詰め、期限切れ、再送を拒否した。TLS層の確認であり、wpa_supplicant及びFreeRADIUSでの拡張メッセージ処理、最終成功ゲート、4VMでの片側拒否は未実施。

## OSSへの接続で残る作業

- Crypto-Bindingに成功した後、保護された最終Resultを返す前にChallenge／Responseを処理する状態を両ロールへ追加する。再送はEAPの応答キャッシュと整合させ、別セッションのレコードは受理しない。
- Vendor-Specific TLV候補には配備者が使用できるPENが必要。例示用PEN 32473は送信用に採らない。PENの割当を前提としない隔離試験の候補として、EAP-Payloadで実験用EAP Type 255を運ぶ方法がある。既存の内側EAP-TLSと連鎖させる場合は、追加内側方式の鍵履歴更新、Intermediate-Result、Crypto-Bindingを含めて確認する。現時点の符号化はこの選択に依存させていない。 [RFC 9930 §§4.2.8、6](https://www.rfc-editor.org/rfc/rfc9930.html) · [RFC 5612 §2](https://www.rfc-editor.org/rfc/rfc5612.html#section-2) · [RFC 3748 §5.8](https://www.rfc-editor.org/rfc/rfc3748.html#section-5.8)
- 模擬署名鍵とReference Valueを端末登録に結び付け、最終EAP成功・Access-Acceptを評価成功に依存させる。両端の評価合格と片側不合格を4VMで確認してからPhase 5へ進む。Phase 5の生成・配送、両端受領、MKA登録、永続世代、取消し及びMACsec疎通は未実施。
