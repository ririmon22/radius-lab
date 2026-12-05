# Phase 3 TLS 1.3 TEAP固定版への接続

基準は `2dce043`／`cbf16cd`。EAP-TLSの既設構成とPhase 1〜2の試験結果は[従来の記録](phase3_tls13_components.md)を参照する。今回のTEAPは別ビルド・別設定とした。

## 実装と選定

| 対象 | 接続内容 |
|---|---|
| wpa_supplicant 2.12 | `eap_teap.c` からOpenSSLバックエンドの接続済み `SSL *` を借用する。Exporterでseed、独立したMSK／EMSK系のS-IMCK、最終MSK／EMSK、Session-Idを生成する。Crypto-Bindingの入力に既存パーサーが取得したOuter TLVを使用する。内側認証に成功し、結合を検証し、保護されたResultを受信するまで `getKey`／`getSessionId` を公開しない。 |
| FreeRADIUS 3.2.11 | `rlm_eap_teap` のTLS接続でTLS 1.3を許容し、クライアント証明書を要求する。`eap_teap.c` の初期seed、鍵履歴と最終鍵の導出を共通部に接続した。固定版のCrypto-Binding処理がダイジェスト、双方のOuter TLV、Nonce、フラグとMACを扱う。`COMPLETE` まで成功返却とMPPE鍵の追加を遅らせ、EMSKはNASへ返さない。RADIUS側にも既存のOCSP StaplingとEAP-TLS保護成功の限定改修を適用する。 |
| 内側方式 | 既存の両ロールが実装し、PKIを隔離プロファイルで再利用できるEAP-TLSを候補とする。外側・内側ともTLS 1.3に限定し、証明書、CRL、OCSP、サーバー名を試験設定に含める。試験は同一端末の合成資格情報を両層で使用する。別端末の資格情報の組み合わせや、後続PhaseでのEvidence・セッションとの結合は検証対象に残す。 |

seedはTEAP Type 55をExporterコンテキストとする40 octet。鍵履歴はMSK／EMSKの各64 octetを入力とし、各履歴で40 octetのS-IMCKと20 octetのCMKを維持する。最終鍵は選択したS-IMCKから各64 octetを導出する。Session-IdはType 1 octetとExporter出力64 octet。Compound MACはヘッダーを含む80 octetのTLV、TEAP Type、サーバー側、端末側の順のOuter TLVを入力とし、それぞれのMAC欄をゼロにして握手で選ばれたハッシュで計算し、先頭20 octetを使う。[RFC 9427 §2](https://www.rfc-editor.org/rfc/rfc9427.html#section-2) · [RFC 9930 §§2.3、3.6、4.2.13、6](https://www.rfc-editor.org/rfc/rfc9930.html)

固定版が保持する断片・再送処理を利用する。初期メッセージを分割したときのOuter TLV連結、重複や予期しない順番のTLV、異常系での状態再同期は実TEAP上での確認が必要。鍵導出の単体試験でこれらの状態遷移やNAS動作まで確認した扱いにはしない。

## 再現手順

1. 承認済み台帳に従って公式の各アーカイブを署名検証する。ビルドスクリプトは固定SHA-256を再照合する。
2. 専用ゲストへソースとパッチを読取専用ISOで搬入する。`scripts/phase3/build_teap13.sh peer|server <アーカイブ> <新規ディレクトリ> <専用OpenSSL>` を各ロールで実施する。サーバーは実験モジュールを有効にし、専用のインストール先を作る。
3. NICのない専用ゲストまたは隔離名前空間で `scripts/phase3/teap13_loopback.sh <非公開の合成試験資格情報> <サーバーprefix> <eapol_test> <新規試験ディレクトリ>` を実施する。`RLAB_TEAP_CONFIG_CHECK_ONLY=1` はリッスンせず設定検査のみを行う。
4. `scripts/phase3/build_binding_fault_peer.sh <ビルド済みpeerソース> <新規作業ディレクトリ>` で故障注入専用の `eapol_test` を作る。手順3の末尾引数に `binding-reject` を加え、このバイナリで改変マーカーとAccess-Rejectを確認する。通常用バイナリの試行は既定の `accept` を使用する。
5. A/Bで `patch` が利用できない場合、ホストで手順2に `RLAB_TEAP_PREPARE_ONLY=1` を付けて検証済みtar.gzへパッチを適用する。成果の `wpa_supplicant-2.12` をtar.gzに固めてSHA-256を記録し、ソースだけを読取専用ISOで搬入する。ゲストで `build_teap13.sh peer-prepared <準備済みtar.gz> <新規ディレクトリ> <専用OpenSSL> <準備済みtar.gzのSHA-256>` を実行する。
6. 4VMの専用環境で `tests/phase3/wired_teap_trial.py <既設run> <新規試行ID>` を実行し、hostapdの結果反映、Switchの認可と転送を照合する。

## 確認結果

| 項目 | 判定と条件 |
|---|---|
| 共通部の単体試験 | `bash tests/phase3/run_tls13.sh` 終了0。ホストOpenSSL 3.5.5でTLS 1.3相互TLS、鍵導出、独立期待値とのCompound MAC照合と不一致の拒否。模擬Evidenceとペア世代の単体試験も終了0。 |
| ホスト用の両OSSビルド | Clang 21.1.8／OpenSSL 3.5.5で成功。Supplicantは `wpa_supplicant`、`eapol_test`、`wpa_cli`、サーバーは `radiusd` と `rlm_eap_teap.so` を生成。ホストGCC 15の固定版Supplicantビルドで既存ソースのconst修飾診断が起きたため、Clangに変更した。ホストにパッケージをインストールせず、既存のlibtalloc開発パッケージを一時領域に展開した。 |
| FreeRADIUS設定検査 | `radiusd -C` 終了0。外側、内側、証明書登録判定の仮想サーバーを読み込んだ。 |
| RADIUSゲストの両OSSビルド | Ubuntu 22.04のGCC 11.4.0で成功。`ldd` で両バイナリの `libssl.so.3`／`libcrypto.so.3` が専用OpenSSL 3.5.10のprefixを参照することを確認。 |
| 実TEAP正常 | RADIUSゲスト内の隔離ネットワーク名前空間で `eapol_test` と実FreeRADIUS間の通信を測定した。EAP Type 55、外側・内側TLS 1.3、保護されたResultの後にAccess-Accept、最終EAP-Success、`MPPE keys OK: 1  mismatch: 0`。 |
| 実TEAP結合不一致 | 上と同じ条件で、試験専用peerが結合応答の両MAC欄を1 bitずつ変更。注入マーカー、Access-Reject、`MPPE keys OK: 0  mismatch: 1`、最終失敗を確認した。peer内の中間状態の成功メッセージは出たが、Access-Accept及び最終EAP-Successは観測されなかった。 |
| 期限切れOCSP応答 | 初回試行では失効応答の `Next Update` を過ぎており、FreeRADIUSがTLSエラーで拒否した。既存CA・同一サーバー証明書向けに更新済みの応答へ差し替えると正常試行が成立した。失効確認の設定を維持した。 |

## 固定配布物

| 配布物 | SHA-256 | 署名確認 |
|---|---|---|
| wpa_supplicant 2.12 | `08e23937e16d0155e55cab2b51f51fbe10d80a1aa91c4e15442645059b737ef6` | 既存台帳のVALIDSIGを参照。署名鍵の指紋は `EC4AA0A991A5F2464582D52D2B6EF432EFC895FA`。 [公式配布](https://w1.fi/releases/) |
| FreeRADIUS 3.2.11 | `6cc6be535ca33ad13080b7d4114b75f810a946f11ae0788f54557a271066b114` | 搬入物を `gpgv` で再検証。署名鍵の指紋は `BF2384EC6938B9744B03E2A620E37C25995B4F85`。 [公式配布](https://freeradius.org/releases/) |

ゲスト実測の証跡は非公開の試験領域に保持する。`live-status-03.json` はゲストビルドと期限切れ応答による失敗、`live-diag-01.json` は拒否原因とリンク先、`live-trial-02.json` は更新後の再試験、`live-fault-status-01.json` は正常・改変試行を記録している。先に試した新規VMのoverlayは稼働中の既設RADIUSイメージの書込ロックにより起動できなかったため、専用RADIUSゲスト内で名前空間を分離した。ホストの名前空間作成も権限で拒否され、ホスト上での実通信試験は実施していない。

| RADIUSゲストの成果物 | SHA-256 |
|---|---|
| 正常試験用 `wpa_supplicant` | `3375e5f9fa400c659ab1d06b519ea8481b5daf5e7a5b790af6612f5360a37019` |
| 正常試験用 `eapol_test` | `4899d86debaf89cfa5b9bda46fcd4481fb1477c0c9dd5cef05c1290c5c2190bc` |
| 改変試験用 `eapol_test` | `888aac9db6ece7ceb031c4d3c3d31ae2cb095b75a37f857191d097732e225f7b` |
| `radiusd` | `2a527c770df5bb3df07496b652888ee65fa87ed18d448290777ea2c9ade40d5a` |
| `rlm_eap_teap.so` | `57001f1f2750cd5b3eb498db8274ccc642907ba5a39a866afd8e67ab01745c7e` |

## 4VM結果と最新の再開地点

| 試行 | 結果 | 証跡 |
|---|---|---|
| A/B上のビルド | 初回は両ゲストに `patch` が存在せず終了。ホストで検証済みソースにパッチを適用し、ソースだけをISOで搬入する方式でA/Bともビルドできた。両端のOpenSSLリンク先は専用prefix。 | `wired-build-status-a.json`、`wired-build-status-b.json`、`wired-r2-status-a.json`、`wired-r2-status-b.json` |
| 4VM正常系、修正前 | A/BともEAP Type 55、TLS 1.3、TLS_AES_128_GCM_SHA256、内側EAP-TLS、EAP成功。hostapdで2端末が認証された。Aのみの認証時は閉鎖。双方の認可後に転送適用、双方向ping成功。AのLogoff後は双方向とも不通。nftablesの適用前後を記録し、試験の後処理は完了。 | `phase3-wired-teapwired01.json` |
| 4VM結合不一致、修正前 | Bは認証成功。AがCompound MACを改変し、hostapdはAをEAP-Failureと判定した。AのSupplicant側の最終失敗イベントを観測できず、確認項目は不合格。改変後の双方向疎通試験には到達しなかった。後処理は完了。 | `phase3-wired-teapwiredreject.json`、`wired-fault-diag-a.json`、`wired-fault-diag-switch.json` |
| 最終EAP判定の修正版 | 固定版peerの `DECISION_UNCOND_SUCC` では、外側のEAP-Failureを無視し、タイムアウト時に成功へ進むコードもあった。保護されたResultを確認した状態を `DECISION_COND_SUCC` とし、後続の最終結果を待つよう変更した。A/Bの通常版とAの故障注入版はビルド完了。修正版の実TEAP再試験は未実施。 | `status-handoff-a.json`、`status-handoff-b.json`、`wired-r3-build-a.json`、`wired-r3-build-b.json` |

引継ぎ時にQMPでA、B、Switch、RADIUSの全VMが稼働中と確認した。各ゲストのプロセス一覧では、`radiusd`、`eapol_test`、`wpa_supplicant`、`hostapd`、`switch_controller`、`make`、`cc1` は観測されなかった。A/Bは修正版ソースISO、RADIUSはTEAP試験ISOを `/mnt/rlab-teap` に読取専用でマウントした状態。Switchの既設ISOは `/mnt/step07c` に残っている。試験プロセスの追加起動やISOの交換を伴わずに状態を確認した。

再開時はA/BのソースISOをアンマウントし、元の資格情報入りISOを `/mnt/step07c` に復元する。RADIUSのTEAP試験ISOは再試験まで必要で、OCSP応答の期限を先に照合する。修正版で通常と `--binding-reject` を別の試行IDで実行し、AのEAP-Failure、hostapdの拒否、認証済みBだけでは双方向転送できないことを確認する。TEAP試験完了後はRADIUSの元のISOも復元する。Phase 3の完了判定とPhase 4〜5のトンネル統合は、修正版の再試験後に行う。

## 修正版での4VM再試験

A/Bは元の資格情報入りISOを復元し、RADIUSゲストのUTC時刻と既存OCSP応答の `Next Update` を照合した。再開時のRADIUS時刻は2026-12-04 12:27:07 UTC、有効期限は2026-12-05 10:36:04 UTCだった。TLS 1.3、CRL、OCSPの設定は維持した。

- `teapr3normal01` は合格。A/Bとも外側TEAP Type 55、TLS 1.3、TLS_AES_128_GCM_SHA256、内側EAP-TLS、最終EAP-Successを記録した。修正版の最終EAP判定に必要なCrypto-Bindingと保護されたResultは固定版接続パッチの成功ゲートとして照合した。hostapdで両端が認証され、Aのみの認証では閉鎖、両端認可でSwitchがルールを適用し、双方向pingはともに終了0、AのLogoff後はともに終了1。両端の初期閉鎖も確認した。証跡は `phase3-wired-teapr3normal01.json`。
- `teapr3reject01` ではAのCompound MAC故障注入マーカー、RADIUSのAccess-Reject、Aの最終EAP-Failure、hostapdのA拒否を照合した。Bが認証・認可済みの時点でも転送は閉鎖され、双方向pingはともに終了1。65秒後もAの成功イベントは観測されなかった。試行は65秒後にもBの認可が維持されることを要求したため、その時点の疎通確認へ進まず終了した。再試験ではBのみ認可の確認を拒否直後に維持し、65秒後はAの失敗継続と双方向閉鎖を要求した。証跡は `phase3-wired-teapr3reject01.json`。
- `teapr3reject02` は合格。Aの改変、RADIUSのAccess-Reject、Aの最終EAP-Failure、hostapdの拒否を再確認した。直後はBが認証・認可済みでも、A/B両方向のpingは終了1。65秒後もAのEAP-Successはなく、Switchは `accepted_a=0`、`transfer=closed`、`lease_ms=0` で、双方向とも終了1。65秒後にはBの認可も解除されていた。証跡は `phase3-wired-teapr3reject02.json`。

Phase 3の今回の機能試験は合格。断片化したOuter TLV、再送・順序異常の網羅的な検証は引き続き未実施。全試行で後処理完了が記録され、各VMで既設ISOの読取専用マウントに戻った。試験用プロセスと `br-rlab10` の残存なしを確認した。後処理の証跡は `resume-r3-clean-{a,b,switch,radius}.json`。

## 2026-12-05の再実測

QMPで4VMとA/Bの既設資格情報ISOを確認。RADIUSのUTC 13:00:56時点でOCSP応答とCRLが期限切れだった。同じ試験CA・サーバー証明書と既存失効台帳から両方を更新し、署名検証後に別の読取専用ISOで搬入した。OCSPの有効期限は12月6日13:01:18 UTC、CRLは12月7日13:02:08 UTC。TLS、CRL、OCSPの要求は維持した。

| 試行ID | 結果 | 証跡 |
|---|---|---|
| `teapdec05good` | 合格。A/BのTLS 1.3 TEAPと内側EAP-TLSから、Crypto-Binding・保護されたResultを要求する検証済みのコード経路を経て最終EAP成功。hostapdで両端認証、片側では閉鎖、双方認可後に転送適用。A/Bのpingは初期1/1、開通0/0、Logoff後1/1。 | `phase3-wired-teapdec05good.json` |
| `teapdec05bad` | 合格。Aの注入マーカー、RADIUSのAccess-Reject、Aの最終EAP-Failure、hostapdのA拒否を照合。Bのみ認可時は転送閉鎖でping 1/1。65秒後もAに最終成功がなく、`accepted_a=0`、`transfer=closed`、`lease_ms=0` とping 1/1を確認。 | `phase3-wired-teapdec05bad.json` |

両試行の後処理は完了。全ゲストの元のISOが `/mnt/step07c` に読取専用でマウントされ、試験プロセスと `br-rlab10` の残存なしを確認した。RADIUSに戻した元のISOの失効情報は期限切れ。続く試験では中断状態や次回のUTCを確認し、更新済み媒体を再使用または更新する。後処理証跡は `dec05-clean-{a,b,switch,radius}.json`。
