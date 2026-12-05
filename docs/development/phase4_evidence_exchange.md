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

## TEAP用フレーミングと最終Resultの判定

`src/attestation/teap_policy.c` に、RFC 9930のVendor-Specific TLVヘッダーと、TEAPセッションごとの評価判定を実装した。PENを呼出元の設定から受け取り、試験コード以外ではPENを固定しない。外側の必須フラグ、長さ、予約領域、PENを照合し、例示専用の32473は拒否する。この交換は内側EAP-TLSの認証後に行う接続ポリシーの評価として扱い、MSK／EMSKを別途導出しない。必須Vendor TLVは保護された最終Resultと別メッセージで送る。 [RFC 9930 §4.2.8](https://www.rfc-editor.org/rfc/rfc9930.html#section-4.2.8) · [RFC 5612](https://www.rfc-editor.org/rfc/rfc5612.html)

受信側・送信側の両APIは内側認証とCrypto-Bindingの成立を要求する。サーバー側はセッションごとに一度だけChallengeを発行し、受理前、検証失敗後、期限切れ後は最終Resultを許可しない。OpenSSL相互TLSのメモリー内試験で、正常時だけの許可、正しく署名された異なる測定値、PEN不一致、長さ不正、結合未確認、期限切れの拒否を確認した。試験の数値はメモリー内でのみ使用し、実配備用のPENは未確定。

次の接続箇所はFreeRADIUSのIntermediate-ResultとCrypto-Binding応答の検証後、およびSupplicantの保護済みTEAPデータの処理。サーバーは検証済みの結果だけで保護された最終Resultに進み、Supplicantは設定されたPENとセッション内の順序を検査する。両OSSの接続、4VMでの両端合格・片側拒否、Phase 5の実行は残件。

## PENを必要としない隔離プロファイル

プロジェクト資料・設定から使用権を確認できるPENは見つからなかった。Vendor-Specific TLVの既存設定APIを維持し、配備には使用権のあるPENを外部設定する。例示用32473を送信せず、他組織の番号を流用しない。配備者に利用可能なPENがなければ、IANAへの申請が必要。今回の隔離環境では申請せず、実験用EAP Type 255をTEAPのEAP-Payloadとして運ぶ方式を採用する。Type 255は同じ実験プロファイルの両端に限定し、標準実装との相互運用性は保証しない。 [RFC 9930 §4.2.8](https://www.rfc-editor.org/rfc/rfc9930.html#section-4.2.8) · [RFC 9371 §2.1](https://www.rfc-editor.org/rfc/rfc9371.html#section-2.1) · [RFC 5612](https://www.rfc-editor.org/rfc/rfc5612.html) · [RFC 3748 §5.8](https://www.rfc-editor.org/rfc/rfc3748.html#section-5.8)

実験フレームはTEAP必須EAP-Payload TLV、EAP Request／Response、Type 255、4 octetの実験識別子、既存の版付きEvidenceレコードで構成する。TLV長とEAP長、識別子、種別を照合する。既存PENの経路とは同じ評価状態と期限判定を再利用するが、応答の搬送方式を途中で変更すれば拒否する。OpenSSL相互TLS上で正常測定値の合格、正しく署名された不一致測定値の拒否、EAP長不正とIdentifier不一致の拒否を確認した。

固定版での次の接続箇所はFreeRADIUS 3.2.11の `eap_teap_process_tlvs()` のIntermediate-Result・Crypto-Binding応答検証後と、wpa_supplicant 2.12の `eap_teap_process_phase2()` におけるEAP-Payload処理。先に既存内側方式のIntermediate-Resultと結合を完了し、実験交換に移る。追加内側方式として扱う場合の無鍵ポリシー、鍵履歴と追加のIntermediate-Result／Crypto-Bindingの接続が残る。応答再送にはSupplicantの外側EAPキャッシュの `lastRespData` を使用し、上位でChallengeを再発行しない。RADIUS側の再送と新規パケットの識別、登録証明書と公開鍵・Reference Valueの対応、両OSSでの最終Resultゲートは実装・実測が残る。4VMの評価経路とPhase 5は未実施。

## 証明書による登録情報の選択と第2ラウンド

`evidence_registry_select()` は、相互認証を要求して完了した非再開のサーバー側TLS 1.3接続から、端末証明書のSHA-256指紋を取得する。完全一致する登録が一件だけあり検証鍵を持つ場合に、登録済み端末ID・検証鍵・Reference Valueを返す。Challengeに含める端末IDはこの結果から選ぶ。受信したEvidenceに含まれる識別情報を登録検索に使わない。元の接続と登録配列は呼出側がセッション中保持する。OpenSSL相互TLS試験で登録一致、未登録、重複登録、クライアント側接続の拒否を確認し、選択した登録情報で実験用Evidenceを検証した。OSS用の登録設定読込みは未実装。

Type 255を無鍵の第2内側方式として扱う場合、第1ラウンドの内側EAP-TLSとIntermediate-Result／Crypto-Bindingを完了してから開始する。評価成功後、各鍵履歴を直前のS-IMCKと全ゼロ32 octetのIMSKで一度進め、新しいCMKで第2ラウンドのIntermediate-Result／Crypto-Bindingを検証する。成功した第2ラウンドのS-IMCKから最終鍵を導出し、保護されたResultと最終EAP成功へ進む。既存 `teap13_chain(..., NULL, 0, ...)` の出力が、両端でゼロIMSKを使った対照Exporterと一致することをOpenSSLで確認した。 [RFC 9930 §§3.6.2、6.2.1、6.2.2、6.4](https://www.rfc-editor.org/rfc/rfc9930.html) · [RFC 9427 §2.2](https://www.rfc-editor.org/rfc/rfc9427.html#section-2.2)

固定版の統合差分は残っている。Supplicantの `eap_teap_process_crypto_binding()` は現行パッチの `binding_verified` が真なら次の結合を拒否する。FreeRADIUSの `eap_teap_derive_imck()` は64 octetの内側MSKを要求し、`eap_teap_process_tlvs()` は `result_final` と受信Resultを既存の完了遷移に使用する。第1・第2ラウンドを明示的に管理し、受信順序と再送を区別する接続が必要。今回は両OSSの統合ビルド・実TEAP・4VMを開始しておらず、その段階の実行時エラーは取得していない。ローカル試験の初回ビルドは登録配列の初期化が `-Werror=missing-braces` で失敗し、暗黙ゼロ初期化に修正して再試験は終了0。
