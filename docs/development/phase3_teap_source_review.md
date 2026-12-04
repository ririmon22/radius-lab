# Phase 3 TLS 1.3トンネル候補の固定ソース照合

RFC 9930のTEAPでTLS 1.3を選ぶ場合、RFC 9427の導出を使用する。外側TLSの成立に加え、TEAP Session-Id、Exporterによるseed、TLS 1.3のIMSK・IMCK・MSK/EMSK導出、ネゴシエートしたHKDFのHMACによるCompound MAC、TLVと最終成功の順序を両側で揃える必要がある。[RFC 9930 §§1・3.8](https://www.rfc-editor.org/rfc/rfc9930.html) · [RFC 9427 §§2.1・2.2](https://www.rfc-editor.org/rfc/rfc9427.html)

| 固定候補 | ソースで確認したこと | Phase 3の判定 |
|---|---|---|
| wpa_supplicant 2.12とhostap 2.12.1の共有TEAPコード | `src/eap_peer/eap_teap.c` と `src/eap_server/eap_server_teap.c` にExporterによるseed取得。共有 `src/eap_common/eap_teap_common.c` のIMSK・IMCKとCompound MACはRFC 7170経路を使用。2.12.1の公式tarでも共有関数が `eap_teap_tls_prf` を呼ぶ | TLS 1.3導出の完成を確認できず、組合せの採用は保留。 [hostap公式配布](https://w1.fi/releases/) |
| FreeRADIUS 3.2.11 | `rlm_eap_teap.c` は `eaptls_session(..., false)` でTLS 1.3を禁止。`eap_teap.c` にはRFC 7170のseedとCrypto-Binding生成・照合がある。公式リリース・勧告のTEAP修正状況も参照 | 既存のPhase 0用EAP-TLS構成を維持する。TLS 1.3制限だけの解除では採用条件を満たさない。 [固定版](https://github.com/FreeRADIUS/freeradius-server/releases/tag/release_3_2_11) · [上流のセキュリティ通知](https://www.freeradius.org/security/) |
| FreeRADIUS 4.0.0 alpha1 | 既存取得済み公式tarで `rlm_eap_ttls` を確認し、`rlm_eap_teap` は見つからなかった。4系文書のTLS 1.3説明だけではTEAP対応の根拠にならない | 対応版を固定できず保留。 [4系モジュール文書](https://www.freeradius.org/documentation/freeradius-server/4.0.0/reference/raddb/mods-available/eap.html) |
| EAP-TTLS | RFC 9427はTLS 1.3用の導出を定義。TEAPのCompound MAC／Crypto-Bindingを同じ方法で提供する根拠は得られなかった | 置き換えによる保証範囲の変更を要するため、候補のまま。 [RFC 9427 §2.4](https://www.rfc-editor.org/rfc/rfc9427.html#section-2.4) |

現時点で両端を実機検証へ進められる固定版の組合せは未選定。次は、RFC 9427のTEAP導出とRFC 9930の結合を証明できる固定版実装を確認する。既存OSSに適用する場合は両ロールの限定改修、既存暗号ライブラリ利用、既知の導出テストベクトル、相互運用試験を一組にしてレビューする。採用条件を満たした後に別EAPプロファイルで実測する。Phase 4／5の評価・ペア鍵配送の接続先もこの成立を待つ。

Phase 6は既存HW-01を再利用する。候補BSH-G08MBのマニュアルではEAPOL透過と802.1Xの同時動作に制約がある。調達済み機材の有無、実機の型番・ファームウェア・鏡像観測点を確認したうえで、認証中継、MKAとMACsec転送、S–R分離を同時試験する必要がある。今回の4VMを実機証跡へ転用しない。[HW-01](e2e_verification_plan.md) · [メーカーのマニュアル](https://www.iodata.jp/lib/manual/bsh-gxxm/index.html)
