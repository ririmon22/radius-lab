# Level 0 — TLS 1.3 / RFC 9190 追加調査と試験条件

変更履歴（2026-12-02） — ユーザーの方針変更を受け、TLS 1.2からTLS 1.3へ第一候補を変更。理由は、Level 0のEAP-TLSをRFC 9190に合わせ、TLS 1.3の鍵導出と失効確認を後続レベルの前提として検証するため。TLS 1.2は独立した互換性・切り分けケースに残す。TLS 1.3が成立しない場合は原因、根拠、影響、修正候補を提示し、ユーザーの承認を得てからTLS 1.2の試験を行う。ネゴシエーションによる自動フォールバックは許容しない。 [STEP 03認証調査](level0_step03_authentication_oss.md) · [STEP 04](level0_step04_system_design.md) · [STEP 05](level0_step05_software_design.md)

## 基本プロファイル

TLS 1.3のEAP-TLS（RFC 9190）、`TLS_AES_128_GCM_SHA256`（0x1301）、ECDSA P-256（`ecdsa_secp256r1_sha256`）とSHA-256、ECDHE P-256（`secp256r1`、OpenSSL名 `prime256v1`）、HKDF-SHA256、用途別X.509による相互認証を第一候補とする。cipher suiteはAEADとHKDFのハッシュを指定し、鍵共有グループと署名方式は別に指定・観測する。認証サーバー名はSANの `radius.level0.test`、端末は個別鍵、clientAuth、登録済み証明書で判定する。初回ケースは完全ハンドシェイク、再開と0-RTTは無効化を確認する。試験用の設定を限定することと、実装がRFC 8446の必須機能を持つことは別に確認する。 [RFC 9190 §§2.2–2.5](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.2) · [RFC 8446 §§7・9](https://www.rfc-editor.org/rfc/rfc8446.html#section-7)

## OSS対応と設定候補

| OSSと確認範囲 | 具体的な設定案と条件 |
|---|---|
| wpa_supplicant 2.11公式配布 | `wpa_supplicant/Makefile` と `src/eap_peer/eap_tls.c` でTLS 1.3ビルド経路、保護された成功通知のACK、Exporterを確認。`CONFIG_DRIVER_WIRED=y`、`CONFIG_EAP_TLS=y`、`CONFIG_IEEE8021X_EAPOL=y`、`CONFIG_EAP_TLSV1_3=y`、`CONFIG_TLS=openssl`、`CONFIG_CTRL_IFACE=y` を候補。実行設定は `ap_scan=0`、`key_mgmt=IEEE8021X`、`eap=TLS`、`eapol_flags=0`、`ca_cert`・`client_cert`・`private_key`・`domain_match`。version限定は `phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"`。最終採用hostap版で再照合。 [公式2.11配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) |
| Supplicantのsuite・group・署名 | 固定版の `openssl_ciphers` は `SSL_set_cipher_list` の経路で、TLS 1.3のsuite限定には使わない。サーバー側の絞り込みを初回PoCの主制御とする。端末側も限定する場合は、当該プロセスに限るOpenSSL設定の `Ciphersuites=TLS_AES_128_GCM_SHA256`、`Groups=P-256`、`SignatureAlgorithms=ecdsa_secp256r1_sha256` を比較し、`OPENSSL_CONF` の読込み・実際のClientHelloを確認する。OS標準設定は変更しない。 [OpenSSL SSL_CONF_cmd](https://docs.openssl.org/3.5/man3/SSL_CONF_cmd/) · [OpenSSL設定](https://docs.openssl.org/3.5/man5/config/) |
| FreeRADIUS 3.2.11公式タグ | `src/modules/rlm_eap/libeap/eap_tls.c` の保護成功通知とExporter分岐、`mppe_keys.c` のMSK/EMSK・Method-Id導出を確認。既存の `eap` / `tls-config` で `default_eap_type=tls`、`tls_min_version="1.3"`、`tls_max_version="1.3"`、`cipher_suites="TLS_AES_128_GCM_SHA256"`、`group_list="prime256v1"`、`sigalgs_list="ecdsa_secp256r1_sha256"`、`cache { enable=no }`。EAP-TLSインスタンスは証明書必須。`certificate_file`・`private_key_file`・`ca_file` と検証用 `ca_path` を分離して指定する。鍵共有の実効値、保護成功通知と拒否ポリシーの順序、サーバーstaplingは下記ゲートで確認。 [固定版EAP設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/eap) · [固定版TLS実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) |
| hostapd / NAS | `driver=wired`、`ieee8021x=1`、`eap_server=0` と専用RADIUS宛先は既存案。外部EAP-TLSの暗号ネゴシエーションはSupplicantとFreeRADIUSの間。hostapdはEAP中継、RADIUS応答検証、ポート状態を担当。Level 0でMKAは起動しない。 [公式hostapd 2.11配布](https://w1.fi/releases/hostapd-2.11.tar.gz) · [RFC 3579](https://www.rfc-editor.org/rfc/rfc3579.html) |
| OpenSSL | TLS 1.3とExporterを使う機能上の最低参照は1.1.1。構築版は修正済みのOS配布版を優先する。AlmaLinux 8の1.1.1k系列とUbuntu 22.04の3.0.2系列はOS修正版のヘッダ、実リンク、ポリシーを照合。専用版は保守中の3.5 LTS（STEP 03の比較点3.5.10）を候補とし、採用時点の修正を再確認。1.1.1が機能下限であることは採用可否の保証にならない。 [1.1.1 Exporter API](https://docs.openssl.org/1.1.1/man3/SSL_export_keying_material/) · [上流保守方針](https://openssl-library.org/policies/releasestrat/) · [OS配布版調査](level0_step03_authentication_oss.md) |

読み取り専用の実測として、homelabのOpenSSL 3.5.5で `openssl ciphers -s -V -tls1_3 -ciphersuites TLS_AES_128_GCM_SHA256` が0x1301を列挙した。ゲストのビルド、グループ／署名、ネゴシエーション、失効・staplingは未試験。

## Exporterと将来のEAP由来MKA

RFC 9190 §2.3のコンテキストはEAP-TLS Typeを表す1オクテット `0x0d`。OpenSSLの通常の `SSL_export_keying_material` をOSSが利用する。Labelの長さにNULを含めず、コンテキスト長1・有効フラグ1を使用する。

| 出力 | 規格・実装上の対応 |
|---|---|
| 128オクテット | `EXPORTER_EAP_TLS_Key_Material`。先頭64がMSK、残り64がEMSK。TLS 1.3では出力長が結果に影響し、一部だけ使う実装も128を要求して必要部分を使用する。 |
| 64オクテット | `EXPORTER_EAP_TLS_Method-Id`。EAP Session-Idは `0x0d` とMethod-Idを連結した65オクテット。TLSのlegacy_session_idやRADIUS Identifierとは別。 |

wpa_supplicant 2.11は `eap_tls_success` と `eap_peer_tls_derive_session_id`、FreeRADIUS 3.2.11は `eaptls_success`、`eaptls_gen_mppe_keys` と `eaptls_gen_eap_key` に対応箇所がある。FreeRADIUSはMSKを32オクテットずつのMS-MPPE-Recv/Send-Keyへ格納する経路を持つ。EMSKはEAP peer/server 内に保持する。外部RADIUS応答にEMSKが流れないこと、鍵属性が成功時だけ配送されること、Exporterが失敗した場合に許可や鍵配送が成立しないことを試験で確認する。Cアプリは鍵を扱わず、値を画面・pcap復号鍵・ログ・Gitに保存しない。 [RFC 9190 §2.3・2.5](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.3) · [RFC 5247](https://www.rfc-editor.org/rfc/rfc5247.html) · [固定版FreeRADIUS EAP-TLS](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/libeap/eap_tls.c) · [鍵導出実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/libeap/mppe_keys.c)

将来のMKAは、peerとAuthenticatorが同じEAPセッションに対応するMSK・Session-Idを得ることが前提。FreeRADIUS 3.2.11は内部 `EAP-Session-Id` を生成し、virtual server例に `EAP-Key-Name` としての返却例がある。hostapd 2.11の `src/ap/ieee802_1x.c` はMPPE鍵の連結とEAP-Key-Name受領経路、`src/ap/wpa_auth_kay.c` と端末側 `wpa_supplicant/wpas_kay.c` はKaYとの接続箇所を持つ。選定版での属性の要求・返却・フィルタ、65オクテットの保持、双方の相関、CAK/CKNとSA成立は未試験で、将来の承認済みレベルで検証する。Level 0の認証成功や属性の存在だけでMKA互換を判定しない。 [IEEE 802.1X](https://1.ieee802.org/security/802-1x/) · [RFC 7268 §2](https://www.rfc-editor.org/rfc/rfc7268.html#section-2) · [FreeRADIUS固定版設定例](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/sites-available/default) · [公式hostap配布](https://w1.fi/releases/)

## 失効確認と認証前の経路

RFC 9190 §5.4は両側のチェーンで信頼アンカーを除く全証明書の失効確認を要求する。サーバーのCertificate Status Request（OCSP stapling）の**実装は必須**で、運用でサーバーチェーンにstaplingを使うことは推奨。peerがstaplingで検証する場合、対象CertificateEntryに有効なstatusがなければ中断する。staplingを実装しない、または使用しないpeerが認証前に接続性を持たない場合のために、同節は認証後の失効確認もpeerに実装するよう求める。その場合は安全なトランスポートを使い、確認完了までネットワークを信頼せず他の通信を控える。 [RFC 9190 §5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.4) · [RFC 8446 §4.4.2.1](https://www.rfc-editor.org/rfc/rfc8446.html#section-4.4.2.1)

| 候補・条件 | 実現性とLevel 0での扱い |
|---|---|
| 第一候補：サーバーstapling＋RADIUS側ローカルCRL | 端末はEAP-TLS内でサーバーstatusを得るため、認証前の外部IP経路を要しない。PoCの証明書構成候補は試験用信頼アンカーによるリーフ直接署名で、端末側の非アンカーが1枚のとき `ocsp=2` を評価する。2.11のOpenSSLバックエンドは `ocsp=3`（全チェーン必須）を拒否するため、中間CAを使う場合は別の対応版・バックエンドか、全証明書を確認する方法が必要。RADIUS側のクライアント検証は `ca_path` に対応する署名済みCRLを事前配置し、`check_crl=yes` と `check_all_crl=yes`。鮮度・欠落・期限切れ・ローテーションとチェーン全体での結果を試験する。 |
| FreeRADIUS 3.2.11の制約 | 公式固定版で `ocsp` のクライアント証明書照会およびCRL用フラグを確認。ソースとサンプル設定の調査では、EAPサーバー証明書のTLS 1.3 staplingを構成する経路を確認できなかった。3.2.11はハンドシェイク等の技術調査候補で、RFC 9190の合格構成として保留する。技術調査でも失効確認を満たさない状態では一般通信を開かない。4.0.0公式文書には `staple certificate` の記載がある。採用可能な固定版・安定性・依存関係・動作は別途確認し、サーバー変更は承認を得る。 |
| 管理経路からのオフライン事前配布 | 署名済みCRLを認証前に読取り専用媒体等で端末へ渡す案。署名・発行元・鮮度を検証し、ゲストが実際に失効で拒否することを試験する。2.11のOpenSSLコードにCRL機能はあるが、hostapd向けの設定をwpa_supplicantでそのまま使える根拠は未確認。CRLファイルの配布のみでは失効確認を立証できず、サーバー実装のstapling必須条件も別に残る。 |
| 認証後の限定経路での失効確認 | RFCの対応候補として記録。安全な検証先だけに到達し、確認までA/Bの一般通信を遮断する設計と、状態連携を別途要する。承認済みLevel 0の隔離・例外範囲の変更を伴うので現時点では採らず、採否は別レビュー。 |

[FreeRADIUS 3.2.11 TLS実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [3.2.11 EAP設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/eap) · [4.0.0 EAP公式文書](https://www.freeradius.org/documentation/freeradius-server/4.0.0/reference/raddb/mods-available/eap.html) · [wpa_supplicant公式配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [RFC 6960](https://www.rfc-editor.org/rfc/rfc6960.html)

## 試験計画と証跡

| ケース | 合格根拠・観測 |
|---|---|
| TLS13-01 · 版と交渉 | STEP 07で各ビルド・実リンクOpenSSL・設定のハッシュを記録。STEP 08でEAPOLとS–RのpcapからEAPフラグメントを再構成し、ServerHelloの `supported_versions=0x0304`、TLS suite `0x1301` と最終 `key_share=secp256r1 (0x0017)` を確認。legacy_versionやClientHelloの提示だけで判定しない。 |
| TLS13-02 · 相互認証と保護成功 | Supplicantの `STATUS-VERBOSE` 候補（`eap_tls_version`、`EAP TLS cipher`、`tls_session_reused`）とFreeRADIUSの `session-state:TLS-Session-Version`、`TLS-Session-Cipher-Suite`、制限されたTLS診断を突合。CertificateVerify、証明書・staple、暗号化された成功通知0x00は通常のpcapから直接読めないため、OSS診断で署名方式、検証結果、protected successの送受信・応答を確認し、EAP結果・Access-Accept/Rejectと相関する。採用版が必要項目を出せなければ判定不能。 |
| TLS13-03 · 失効・異常系 | サーバー／クライアントそれぞれ正常、失効、期限切れ、不明・欠落・古いstatus／CRLを独立試行。該当する中間CAの失効も確認。名前不一致、不正CA、正規未登録、RADIUS無応答を区別する。失効確認の根拠が得られない場合はRFC 9190合格を保留し、Switchでは許可しない。 |
| TLS13-04 · 鍵と転送 | 成功時のExporterとSession-Id生成の成否、許可されたRADIUS属性の有無のみを記録。認証結果、認可、適用ルール、両方向実受信を分けて判定。拒否・失効・版不一致（TLS 1.2のみを提示する対向を含む）で転送が閉じたままであることを送受信・Switch実カウンタで確認。 |
| TLS13-05 · 互換性と切り分け | 1.3不成立なら到達性、版・suite・group、証明書、失効、保護成功、Exporter・属性、転送適用のどこで止まったかを提示。明示承認後だけ、別の設定・試行IDでTLS 1.2（RFC 5216、`ECDHE-ECDSA-AES128-GCM-SHA256`）の比較を行う。1.2成功を1.3の合格に流用しない。 |

証跡は実行／試行ID・ノード・時刻と一緒に記録する。生pcap、鍵素材、TLS key logはGitに登録せず、鍵を出力するデバッグオプションは使用しない。RFC準拠、ネゴシエーション、受入条件は未試験。採用OSS、stapling、必要な診断項目をSTEP 06で条件化し、STEP 07〜09で確認する。 [RFC 8446 §4.1.3・4.2](https://www.rfc-editor.org/rfc/rfc8446.html#section-4.1.3) · [固定版FreeRADIUS TLS状態属性](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [STEP 04証跡設計](level0_step04_system_design.md)
