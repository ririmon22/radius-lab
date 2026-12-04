# Phase 3 TLS 1.3 TEAP共通部の実装と単体確認

基準は `8ade927`／`1acc73f`。既存候補を再確認し、現行の TLS 1.3 方針でそのまま両端に採用できる固定版は確認できなかった。改修の基準は署名確認済みのwpa_supplicant 2.12とFreeRADIUS 3.2.11。hostap 2.12.1の共有TEAPコード、FreeRADIUS 4.0.0 alpha1、EAP-TTLSとの比較結果は[候補照合](phase3_teap_source_review.md)を継承する。現在のビルド・起動設定と配備済みバイナリは従来のEAP-TLS構成。

## 実装済みの独立コンポーネント

- `src/teap/tls13.c` は接続済み・非再開のTLS 1.3を要求する。Session-IdとseedにTEAP Typeを結合し、内側鍵のIMSK、IMCKのS-IMCK／CMK分割、最終MSK／EMSKを規定長のExporterで導出する。MSK系、EMSK系の履歴を各ロールが独立に管理し、最終履歴は内側方式と結合結果に従って選ぶ。モジュールは成功状態を管理しない。 [RFC 9427 §§2.1〜2.2](https://www.rfc-editor.org/rfc/rfc9427.html#section-2.2)
- Compound MACはOpenSSLのネゴシエート済みTLSハンドシェイクダイジェストとEVP_MAC HMACを使う。固定長の結合TLVのMAC欄をゼロにし、Type、サーバー、Peerの初回Outer TLV列を順に入力し、20バイトを定数時間比較する。TLVの長さ・フラグ・Nonce・再送・状態の検査と、初回Outer TLVの全フラグメント収集は接続先の責務。 [RFC 9930 §§4.2.13・6.3](https://www.rfc-editor.org/rfc/rfc9930.html#section-6.3)
- `src/attestation/evidence.c` は試験用P-256鍵で模擬測定値を署名し、端末ID・EAPセッション・乱数Nonceに結合する。Verifierはローカル信頼台帳由来の鍵と参照値を使用する。照合失敗、期限到達、再利用を拒否する。評価は模擬測定値に限定される。
- `src/attestation/pair.c` は両端評価済み、独立セッション、有効な世代・期限を持つ候補を作り、正しいペアとセッションに結合された両端の受領を管理する。実際のCAK／CKN生成・配送、鍵登録、転送許可への連携、永続世代台帳は未実装。接続失効を検出した呼出元は候補を取り消す。

## 単体確認の範囲

`bash tests/phase3/run_tls13.sh` は終了0。ホストの既存OpenSSL 3.5.5と専用RADIUSゲストのOpenSSL 3.5.10で、一時発行した試験用資格情報でOpenSSLクライアント・サーバー間のTLS 1.3相互証明書検証を実施した。両端のSession-Id、S-IMCK、CMK、MSK、EMSK一致、規定ラベル・コンテキストを直接指定した対照Exporterとの一致、誤ったOuter TLVとMACの拒否を確認した。Compound MACは合成入力に対するPython標準ライブラリHMACの独立期待値とも照合した。確認した規格本文に公式TEAP 1.3テストベクトルを見つけていない。対照Exporterは同じOpenSSL実装で、TLS Exporter自体の独立検証は未実施。試験用鍵と出力値は記録しない。

模擬Evidenceは正常、再利用、別セッション、期限、別署名鍵、参照値不一致を確認。ペア受領は片側評価失敗、片側受領、セッション不一致、双方受領、期限切れ、旧世代の再利用を確認した。双方受領の状態は試験内の結果であり、実鍵の移送・有効化を示さない。

## 固定版への接続と残件

| ロール | 接続する固定版ソースと成功条件 |
|---|---|
| Supplicant 2.12 | `eap_teap_derive_key_auth`、`eap_teap_process_crypto_binding`、`eap_teap_derive_msk`、`eap_teap_get_session_id`。OpenSSL TLSバックエンドから接続済みExporterとハンドシェイクダイジェストを渡し、独立した鍵履歴、フラグとNonce、両方のMAC欄、結果TLVの順序を照合する。 |
| FreeRADIUS 3.2.11 | `rlm_eap_teap.c` のTLS初期化、`eap_teap_init_keys`、`eap_teap_append_crypto_binding`、`eap_teap_validate_crypto_binding` と最終結果処理。TLS 1.3を許可する変更は、内側の認証成功、Crypto-Binding一致、Result成功の順序と一体で実装する。NASに結果・鍵を反映するのは最終成功後。 |
| 両側 | PACの扱い、Outer TLVの断片順序、TLS完了直後のデータ、再開禁止プロファイルを照合する。相互証明書認証を内側認証の省略理由にしない。代表異常の結合不一致を線上で拒否する。 [RFC 9427 §§2.2.1・3〜4](https://www.rfc-editor.org/rfc/rfc9427.html) |

この共通部はまだどちらのOSSビルドにも接続していない。TEAPのパッチ適用後のOSSビルド、別プロファイルの実TEAPトンネル、内側認証、結合からNASまでの統合実測は未実施。代表異常を合格とするのは、両側への接続後に最終EAP成功・NAS許可が出ないことを観測した時点とする。Phase 4・5のトンネル接続、Phase 6の実機試験も未実施。

## 既存構成の回帰実測

隔離4VMで既存バイナリを再利用した。`p3baseline01` はA/B EAP-TLS、認可後の双方向通信、無関係なリンク通知後の継続、対象ポート断・復帰後の遮断を確認。`p3protected01` は両端EAP-TLS、事前共有MKA、MACsec上の双方向UDP、平文遮断、マスク復元を確認。両試行とも終了0で後処理成功。単体ゲストの証跡は `phase3-unit-radius-01.json`、回帰は `phase1-p3baseline01.json` と `phase1-p3protected01.json`。既存回帰の成功はTEAPのNAS反映を示さない。

固定版への接続パッチと別プロファイルのビルド・検査結果は[Phase 3 TLS 1.3 TEAP固定版への接続](phase3_teap13_integration.md)に記録する。
