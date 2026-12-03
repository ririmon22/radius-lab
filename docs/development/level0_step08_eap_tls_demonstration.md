# Phase 0 STEP 08 — EAP-TLS実証

2026-12-03。ユーザーレビューの条件付き合格を受け、FreeRADIUS 3.2.11＋[STEP 07-Cの2パッチ](level0_step07c_radius_feasibility.md)をPhase 0で仮採用する。専用OpenSSL 3.5.10、hostapd 2.12.1、wpa_supplicant 2.12と既存4VMを再利用した。構成はTLS 1.3、AES-128-GCM/SHA-256、ECDHE／ECDSA P-256、相互X.509、再開なし、端末側の厳格OCSP、サーバー側の厳格CRL。TLS 1.2専用の故障入力は隔離名空間に限定し、サーバー設定を維持した。

## 試験仕様との対応

| 試験 | 07-Cから継承する結果 | 08での追加実測と判定 |
|---|---|---|
| TLS-01 · FUNC-01・02、SEC-01・03、TLS13-01〜02 | A/Bがそれぞれ異なる証明書で同時に成功。両アクセスのServerHelloは版0x0304、suite 0x1301、group 0x0017。保護成功0x00、空応答、Access-AcceptとEAP-Success、有線端末で再開なしを確認済み。 | 既存の成功キャプチャを再解析し、ポート別のEAPとRADIUSの一致を確認。異なる初回RADIUS Stateでセッションを開始した。CertificateVerify署名方式は固定設定に基づく。暗号化された署名方式の独立採取は未実施。 |
| TLS-02 · SEC-01、ABN-01、L0-T02・03 | サーバーSAN不一致で端末がDomain mismatchを記録。Access-Reject／EAP-Failure。 | 未信頼CAの端末証明書でOpenSSLエラー20とサーバーのfatal unknown CAを観測。Access-Reject／EAP-Failure。認証項目は合格。一般通信はSTEP 09の判定。 |
| TLS-03 · SEC-01・03、ABN-01 | 端末証明書の期限切れを拒否。 | 有効なOCSP応答を付けた期限切れサーバー証明書で、端末がOpenSSLエラー10、証明書期限切れイベントを記録。Access-Reject／EAP-Failure。認証項目は合格。 |
| TLS-04 · SEC-03、ABN-04、ACC-04 | CRL掲載端末を拒否。 | 署名検証済みのサーバーrevoked応答をcallbackが拒否。クライアントCRL欠落でエラー3、期限切れCRLでエラー12。全てAccess-Reject／EAP-Failure。成立済みセッションの失効通知と実データパスへの反映は未実施。 |
| TLS-05 · FUNC-03、SEC-01、ABN-02 | 同一CAの有効な未登録証明書を拒否。保護成功通知なし。 | Aは正規登録、Bは未登録の有効リーフを同時に投入。Aは認証成功、Bの証明書検証は成功し登録のみ拒否。BはAccess-Reject／EAP-Failure。登録拒否時の保護されたfatal alertと一般通信遮断は受入保留。 |
| TLS-06 · SEC-01、TLS13-05 | 未実施だった。 | TLS 1.2のみを提示する故障対向で、TLS 1.3限定サーバーはfatal protocol version、Access-Reject／EAP-Failure。合格。 |
| TLS-07 · SEC-03、TLS13-03 | 有効なstapleで成功し、欠落、期限切れ、別証明書、署名不正、nextUpdate欠落で認証に失敗。有効応答の差し替えで復旧。 | 既存結果を再利用。今回は署名検証済みのrevoked応答を追加。自動配布・期限監視は未実施。 |
| TLS-08 · FUNC-02・06、SEC-04、TLS13-04 | eapol_testのMPPE照合成功、EAP-Key-Nameの値長65、成功時だけEMSKを内部観測し応答前に除去。 | 新しいループバック対照でも同じ属性長とMPPE照合結果を確認。有線NASのキャプチャではEAP-Key-Nameなし。要求時にだけ返す暫定設定と整合する。有線NASでのEAP-Key-Name／peer Session-Idのライブ突合とMKA互換は未実施。 |
| FUNC-06、L0-T09、SW-08の操作観測 | 07-Cは試験用CLIで起動・状態確認。 | C診断クライアントの明示開始、成功・失敗、状態読戻し、LOGOFF時のローカルポート非認可を確認。後工程の製品メニュー・データパス・リンク監視の合格には含めない。 |

## 4VMでの混在試験

既存の有線NASとUDP/1812を使い、開始時に両方のネットワークを無効にした。同じC診断コードをA/Bで実行し、各役割の証明書だけを読取り専用媒体で分離した。

| 観測点 | 結果 |
|---|---|
| A | `ENABLE_NETWORK 0`受理、EAP Methodイベント、EAP-Success、STATUSでTLS 1.3／指定suite／フルハンドシェイク。LOGOFF受理後は `Supplicant PAE state=LOGOFF`、`suppPortStatus=Unauthorized`。開始受理から成功イベントまで端末内の観測差は約2.0秒。 |
| B | 同じ開始要求が受理され、EAP Methodイベントの後にEAP-Failure、STATUSでFAILURE。開始受理から失敗イベントまで端末内の観測差は約3.0秒。 |
| Switch／RADIUS | hostapdはAで802.1X認証成功を記録。RADIUSのJSONLは証明書検証成功後の登録許可1件、登録拒否1件。許可経路のみ成功時の内部EMSK存在を記録。 |
| QEMU filter-dump | 追加のEAPOLはA–Sで16、B–Sで12。AのEAP-SuccessとLOGOFFが各1、BのEAP-Failureが1。S–RはAccess-Request 11、Access-Challenge 9、Access-Accept 1、Access-Reject 1。 |
| ポート別対応 | NAS-IdentifierとUDPポート／RADIUS Identifierで要求・応答を同じポートに対応付けた。連結したEAP-MessageとL2側のEAPをバイト比較し全件一致。NASが生成するEAP Identity要求とローカルLOGOFFを比較から外した。全22件に16バイトのMessage-Authenticatorが存在。初回RADIUS Stateは2件とも異なる。 |
| 時計と相関 | 前後のシリアル計測からVM間差の上限は約113.2 ms／112.9 msで、暫定100 msを超えた。端末内の時間差とポート・パケットの相関を使用し、VM間の100 ms以下の順序は判定しない。時刻依存の故障試験は単一ゲストで実施した。 |

`wpa_ctrl_open`で要求口と監視口を分け、監視口に`wpa_ctrl_attach`後、`wpa_ctrl_get_fd`を`poll`し、`wpa_ctrl_recv`でイベントを受けた。要求の成否は`wpa_ctrl_request`の戻り値と応答本文を確認し、成功・失敗・ローカルポート状態は別のSTATUS読戻しで確定した。特定のイベント名と状態だけを出し、取得した応答全文はログへ書き出さない。診断ツールの同期要求と本実装のワーカー／世代管理の設計は[STEP 05](level0_step05_software_design.md)を参照。 [公式制御API](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) · [固定ソース配布](https://w1.fi/releases/wpa_supplicant-2.12.tar.gz) · [RADIUS/EAP属性](https://www.rfc-editor.org/rfc/rfc3579.html#section-3)

## 後続工程へのインターフェース

| 境界 | Phase 0で確認したことと受入候補 |
|---|---|
| Supplicant／統括Cアプリ | UnixソケットのイベントとSTATUSを使用。固定版`wpa_supplicant/ctrl_iface.c`はSTATUSに`eap_session_id`を含められる。今回のC診断では値を採取せず、その長さ・戻り値のライブ確認は未実施。端末・アクセスポート・試行世代と状態を管理する。 |
| RADIUS／NAS | EAP-Message、Message-Authenticator、Stateと最終コードをポートに関連付ける。RADIUS Stateは会話追跡用で、RFC 9190のEAP Session-Idとは別。EAP-Key-Nameは要求した診断クライアントの成功時に確認した。既存hostapd有線構成での配送要求と受信の追加検証をPhase 1候補とする。 |
| MKA／MACsec | 固定版`src/eapol_supp/eapol_supp_sm.h`の`eapol_sm_get_key(sm, key, len)`と`eapol_sm_get_session_id(sm, &len)`はOSSプロセス内のAPI。`wpas_kay.c`はEAP経路と`ieee802_1x_create_preshared_mka`経路を持ち、後者は設定済みCAK／CKNを既存KaYに渡す候補。端末A/BのMSKは独立のままとし、共通CAKを別に管理する。鍵値を制御ソケット、通常ログ、レポートへ新たに公開しない。 |
| トンネル型EAP拡張 | NASはEAPを中継し、EAP方式のTLS処理はSupplicantとRADIUSで完結する。wpa_supplicant 2.12の`src/eap_peer/eap_teap.c`に方式固有の処理点がある。通常のEAP-TLSはRFC 9190の成功通知を使用する。追加TLV・認可ゲートの接続位置とTLS 1.3の互換はPhase 3で固定版を照合し実測する。 |

[固定hostapソース](https://w1.fi/releases/wpa_supplicant-2.12.tar.gz) · [RFC 9190の鍵階層と成功通知](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.3) · [端末間保護の設計](e2e_architecture.md)

## 再実行と残課題

- `scripts/step08/run_peer.sh`と`eap_control_probe.c`を役割別読取り専用ISOで搬入する。07-Cの有線RADIUS／Switchの起動手順を使い、Aをaccept、Bをrejectとして既存のwpa_supplicant 2.12ソースと実行バイナリを渡す。
- `make_faults.sh`はGit除外ディレクトリの既存試験CAを新しいディレクトリに複製し、異常入力を生成する。`run_faults.sh`は07-Cのループバック設定をケース別に複製し、閉じたネットワーク名前空間で正対照1件と異常6件を実行する。署名検証済みrevoked応答、サーバー期限切れ、CRL欠落／期限切れ、未信頼クライアントCA、TLS 1.2専用対向を個別に投入した。全6件でAccess-RejectとEAP-Failure、保護成功なし。
- `correlate_capture.py <ローカルpcapディレクトリ> --skip 14 14 24`でSTEP 07-Cのフレームを除いた差分を集計した。実測証跡はローカルの`run-07c-01/step08-live-result.json`、`step08-fault-result-01.json`、`step08-fault-reasons-01.json`、及びQEMUキャプチャ。秘密鍵、共有秘密、鍵値、生pcapをGitに登録しない。
- 仮採用条件として、RFC 9190 §2.1.4の登録拒否時の保護されたfatal alert、パッチの安全性レビュー、OCSP／CRLの定期配布と期限監視を残す。4VMでの異常時の一般通信、Controller適用、再認証と残存許可の検証も今後の判定対象。 [RFC 9190 §§2.1.4、5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.1.4)

**移行判定。** 認証と登録判定の実測をもとにSTEP 09のレビューへ提出できる。仮採用条件を引き継ぎ、一般通信の許可・遮断をSTEP 09で判定する。STEP 09着手はユーザーレビュー後。
