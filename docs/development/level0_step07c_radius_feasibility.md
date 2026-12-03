# Level 0 STEP 07-C — RADIUS実現性検証

## 判定条件

TLS 1.3／RFC 9190、`TLS_AES_128_GCM_SHA256`、P-256 ECDHE／ECDSA、HKDF-SHA256、相互X.509を使用する。直接署名のリーフ、サーバー証明書の有効なOCSP staple、クライアント証明書を検証するローカルCRL、セッション再開なしを初回条件とする。EAPでの保護成功通知、最終EAP応答、EAP-SuccessとRADIUS Access-Accept、登録認可は別の観測点。通常通信の許可や方式選定はこの試験から確定しない。 [RFC 9190 §§2.3、2.5、5.4](https://www.rfc-editor.org/rfc/rfc9190.html) · [試験仕様](level0_step06_test_specification.md)

## 固定入力と静的確認

| 候補 | 入力・署名 | ソース確認と判断 |
|---|---|---|
| FreeRADIUS 4.0~alpha1 | 公式tar.gz SHA-256 `321e3474bd1ed010943a30a39e06e863d28a6cf6495e2cda3511f09eed3c048f` | 最初の隔離PoC候補。 `src/lib/tls/base-h` が `HAVE_OPENSSL_OCSP_H` を明示的に無効化し、`src/lib/tls/ctx.c` のstatus callback登録は同マクロで囲まれる。 `src/modules/rlm_ocsp/ocsp.c` も自身で同マクロを無効化し、同ディレクトリにモジュールのビルド定義がない。記載上のstapling設定を根拠に採用できない。開発版としてのみ照合。 [公式配布](https://www.freeradius.org/ftp/pub/freeradius/) · [上流のalpha案内](https://www.freeradius.org/4.0/alpha.html) |
| FreeRADIUS 4系開発スナップショット | 公式リポジトリHEAD `3e51fc2b274f450ddf14545050347f70ed98c701`。署名鍵の照合は未成立のため静的比較に限定 | `src/lib/tls/base-h` に同じ無効化を確認。開発文書の `staple certificate` 設定例だけでは、この固定点でcallbackが有効なことを示せない。 [固定ソース](https://github.com/FreeRADIUS/freeradius-server/blob/3e51fc2b274f450ddf14545050347f70ed98c701/src/lib/tls/base-h) · [開発設定資料](https://www.freeradius.org/documentation/freeradius-server/4.0.0/reference/raddb/mods-available/eap.html) |
| FreeRADIUS 3.2.11 | 公式tar.gz SHA-256 `6cc6be535ca33ad13080b7d4114b75f810a946f11ae0788f54557a271066b114` | `src/main/tls.c` にpeer失効確認、EAP実装に保護成功とExporterを持つ。公式tar.gzのTLSソースではサーバーstapleを設定・挿入するcallback登録を確認できなかった。限定改修なら既存の認可・構造化ログを維持できるが、検証済み応答を証明書と結び付けてロードし、更新・失敗時をレビューする必要がある。 [固定TLSソース](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [上流セキュリティ通知](https://www.freeradius.org/security/) |
| hostapd 2.12.1内蔵RADIUS | 07-Bの署名済みSHA-256 `994bfae6b4277401eb34a605c8183505408ee85eda4d9648366a4300aa04931c` | `hostapd.conf` のDER応答ファイル、厳格CRLとDN制約。 `src/crypto/tls_openssl.c` のOpenSSL status callback、`src/eap_server/eap_server_tls.c` のTLS 1.3 Exporter、`src/radius/radius_server.c` のMPPE鍵とEAP-Key-Name返却経路を照合。この構成での複数端末の登録管理・構造化ログと、外部Switchと組み合わせた試験は独立の受入項目。 [公式固定tarball](https://w1.fi/releases/hostapd-2.12.1.tar.gz) |

公式FreeRADIUS tarball 2件は `gpgv` でFreeRADIUS公開鍵 `BF2384EC6938B9744B03E2A620E37C25995B4F85` による署名を確認した。OpenSSL 3.5.10とhostap系はSTEP 07-Bで固定した入力を使用する。 [FreeRADIUS配布鍵](https://www.freeradius.org/releases/) · [07-B台帳](level0_step07_environment_build.md)

alpha1の `src/lib/eap/tls.c` にはhandshake完了後の0x00送出分岐、`src/lib/eap/crypto.c` にはEAP-TypeをContextとする128オクテットのExporter、MSK／EMSKの分離とMethod-Id（64オクテット）を使うSession-Idがある。 `ctx.c` はCRL検査フラグを設定する。これらは静的確認の結果で、RADIUSの属性配送、拒否時動作、wire上の成功通知の実測とは区別する。 [RFC 9190 §§2.3、2.5](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.3)

## 中断前の隔離構成とエビデンス

07-Bの停止済み原本から作業overlayを復元し、既存の独立L2を使用。Jammyの依存は署名済みAPT索引で照合し、検証した配布物とともに読取り専用ISOで搬入する。ゲストの取得先を無効化し、標準OpenSSLパッケージを除外。キー、共有秘密、ISOと生ログはローカルのGit除外領域に置く。試験用CAは使い捨てで、CAの秘密鍵は試験ISOからも除外する。

### FreeRADIUS 4.0~alpha1

Jammyの専用ゲストでGCC、Make、Perl、pkg-config、libtalloc 2.3.3、libkqueue 2.3.1、libpcre2等をオフライン導入。OpenSSL 3.5.10を専用prefixに `linux-x86_64 shared no-tests` でビルドし、FreeRADIUSのconfigureに専用include/libとRUNPATHを与えた。 `make` と専用prefixへの `make install` は通過した。初回の `radiusd -v` は終了139。スタックは `fr_openssl_init` → `OPENSSL_init_ssl` → `CRYPTO_malloc` → FreeRADIUSの確保フックを示した。標準OpenSSLとlibssl3の観測版はともに `3.0.2-0ubuntu1.30`。この障害とOCSP callbackのコンパイル除外は別件。生証跡は `run-07c-01/alpha-build-result.json`。

### 試験用PKIの事前確認

オフラインの `openssl verify` で有効な端末と、同じCAが署名した未登録端末の証明書チェーンがともに成功。CRL掲載リーフはエラー23（revoked）、期限切れリーフはエラー10（expired）。サーバーSAN照合は成功し、正常OCSP応答の署名検証と `good` を確認した。これはfixture入力の正対照であり、EAP-TLS経由の結果とは区別する。生証跡は `step07c-offline-pki.log`。 [試験仕様 TLS-01、TLS-03、TLS-04、TLS-07](level0_step06_test_specification.md)

`addr2line` で終了139の位置は `fr_openssl_talloc` の `src/lib/tls/base.c:225`（`strrchr(file, '/')`）。現行4系のNULLファイル名ガードだけを専用診断ライブラリに移して再ビルドすると `radiusd -v` が終了0になり、`4.0.65535 (DEVELOPER BUILD)` と表示した。元のインストール済みバイナリを保持し、診断時だけ専用ライブラリを選択した。OCSP登録条件は変更せず、診断ライブラリからstaple callbackシンボルが公開されていないことも確認。受入条件を満たせないため、alpha1によるTLS-01〜TLS-08の認証通信とRADIUS起動は未実施。 [現行のガード](https://github.com/FreeRADIUS/freeradius-server/blob/3e51fc2b274f450ddf14545050347f70ed98c701/src/lib/tls/base.c)

| 成果物／依存 | 観測値 |
|---|---|
| alpha1 `radiusd` | SHA-256 `275e3a229af1e1f9a7b25560884dfd4f50c62dd167af6b281a9a01792a51eb7b` |
| alpha1 元の `libfreeradius-tls.so` | SHA-256 `83c0425611c80f7e790482eeb7a49dbd7a9c0edb45d2ff9f39bdfa65c58d9093` |
| Jammy専用OpenSSL 3.5.10 CLI | SHA-256 `9f7ccb4df308fbc24ae487c2cc6eb29359446957ef257ccc588a250ceed7e8ae` |
| 主依存・リンク | GCCメタパッケージ `4:11.2.0-1ubuntu1`、Make `4.3-4.1build1`、Perl `5.34.0-3ubuntu1.10`、libtalloc `2.3.3-2build1`、libkqueue `2.3.1-1`、PCRE2 `10.39-3ubuntu0.2`。 `libssl.so.3`、`libcrypto.so.3` は `/home/lab/step07c/openssl/lib/`。 |

### hostapd 2.12.1内蔵RADIUSの比較試験

最初のビルドは `CONFIG_EAP_SERVER` を指定して内蔵EAPが入らず、設定の読込みで失敗。固定版Makefileの実際の条件 `CONFIG_EAP=y` に修正し、`CONFIG_EAP_TLS=y`、`CONFIG_RADIUS_SERVER=y`、有線ドライバ、Unix制御、専用OpenSSL 3.5.10で再ビルドした。 `eapol_test` 2.12のローカル診断ビルドでは、既定の鍵ダンプを無効にし、RADIUSコード・属性長・結果などの許可した行だけを採取した。試験はJammyゲスト内の外部経路のない名前空間で、独立したRADIUSループバックUDP経路を使用。

| 試験 | 実測 |
|---|---|
| C-BASE-01 · 正常 · TLS-01／TLS-08 | 有効staple、厳格CRL、登録DNと一致するクライアントで終了0。peerが保護成功 `0x00` のACKを記録し、その後Access-AcceptとEAP-Success。MPPE照合1成功／0不一致。Access-AcceptのEAP-Key-Nameは属性長67、ペイロード65オクテット。 |
| C-BASE-02 · 失効クライアント · TLS-04 | 正常と同じDNの失効リーフに差し替え、Access-Reject／EAP-Failure、終了252、MPPE照合成功0。 |
| C-BASE-03 · 期限切れクライアント · TLS-03 | 正常と同じDNの期限切れリーフに差し替え、Access-Reject／EAP-Failure、終了252。 |
| C-BASE-04 · 未登録クライアント · TLS-05 | 同一CAの有効なリーフで外側のEAP Identityを同じにし、DNだけを変更。Access-Reject／EAP-Failure、終了252。拒否は `check_cert_subject` の証明書検証条件による。 |
| C-BASE-05 · staple欠落 · TLS-07 | 端末の `ocsp=2` を維持し、サーバーstaple設定を外す故障注入でAccess-Reject／EAP-Failure、終了252。 |
| C-BASE-06 · staple期限切れ · TLS-07 | 短命の署名済みstapleを期限後に供給し、Access-Reject／EAP-Failure、終了252。 |

再ビルドした内蔵RADIUS `hostapd` のSHA-256は `8495d4df00c5ec98fb527e5824b10da4245a50a25aac4f7e9cb57bfa02405f5d`、`eapol_test` は `8d0185856c2ac9b7d8236022415fb1334d5bb8e53529a64eda9390b26bcecaa3`。両方の `libssl.so.3`・`libcrypto.so.3` は専用OpenSSL prefixに解決。測定値はRADIUS/EAP診断に基づく。EAP-Key-Nameの値と鍵素材は記録していない。EMSKの導出関数はソースで確認し、内部呼出しと外部配送なしの網羅的な実測は未実施。生証跡は `run-07c-01/hostap-retry-result.json`。

## 中断前の比較判断

- **中断前の比較ではhostapd 2.12.1内蔵RADIUSを先に評価した。** 同一のTLS 1.3プロファイル、厳格なサーバーstaple、クライアントCRL、保護成功通知、Access-AcceptとMPPE照合を同時に観測できた。単一DN照合は比較用の認可条件で、TLSでの証明書検証から独立した複数端末の登録認可、認証／認可別の構造化ログとセッション相関は未達。既存のRADIUS自作プロセスとのIFについてもレビューが必要。
- **中断時点のFreeRADIUS 3.2.11＋限定改修の未実施項目。** 上流が2026-11-25に公表した3系の修正を含み、既存のunlang／linelogを活用できる。受入にはOpenSSL callbackへの安全なstatus供給と更新・失敗処理を設計し、TLS-01〜08で再検証する必要がある。限定改修自体の実装、ビルド、通信試験は未実施。 [FreeRADIUSセキュリティ通知](https://www.freeradius.org/security/)
- **FreeRADIUS 4系の採用は保留。** 受入を再開する条件は、上流の署名照合済み固定版でOCSP callbackがビルドされ、TLS 1.3で有効応答を配送できること。初期化の診断用ガードでこの条件は変わらない。
- **合格範囲の制限。** 4VM間のS–R実配線での相互運用、複数証明書の同時登録、EMSK内部呼出しと外部配送なしの網羅確認、長時間の応答自動更新、実際のController連動と一般通信の遮断判定は未実施。TLS-03のサーバー期限切れ、TLS-04のサーバー失効・CRL欠落、TLS-06の版不一致、明示的なwire上の鍵共有グループ・署名方式の採取も残る。最終採用はレビューで審議する。TLS 1.2へのフォールバック設定は導入していない。

再実行用コードは [scripts/step07c](../../scripts/step07c)、CA／専用OpenSSLの設定テンプレートは [config/step07c](../../config/step07c)。先に `verify_sources.sh` で配布物を照合し、`certificates.sh` で専用の新規ローカル試験ディレクトリを作る。 `short-lived.ocsp` はpeerの時刻許容幅を含めて期限を過ぎた後に使用する。 `build.sh`、`build_hostap.sh`、`hostap_probe.sh` の入力媒体は読取り専用とし、ホスト・ゲストの標準OpenSSLには手を加えない。


## Phase 0再開後のFreeRADIUS検証

再開時に変更済み設計が指定するFreeRADIUSを対象にした。Ubuntu 22.04のRADIUSゲスト、07-Bから継承したoverlay、専用OpenSSL 3.5.10、hostapd 2.12.1とwpa_supplicant 2.12の既存試験用ビルドを再利用した。FreeRADIUS 3.2.11は配布tarball、固定SHA-256、公開鍵ringによる署名を照合し、専用prefixへ導入した。4系は比較記録として維持する。 [公式セキュリティ通知](https://www.freeradius.org/security/) · [署名済み配布元](https://www.freeradius.org/ftp/pub/freeradius/)

### 改修と試験用設定

| 改修・構成 | 動作と根拠 |
|---|---|
| [OCSP Staplingパッチ](../../scripts/step07c/freeradius-3.2.11-ocsp-staple.patch) | サーバーTLS設定に `ocsp_staple_file` を追加する。OpenSSLのstatus callbackは応答ファイルを毎回最大16 KiB未満読み込み、DER全体、応答署名、信頼ストア、選択済みサーバー証明書と発行者のCertID、単一一致、`good`、`thisUpdate`と`nextUpdate`を検査する。成功時にOpenSSLへDERの所有権を移す。欠落、失効、期限切れ、対象違い、署名不正はfatalとする。対象は専用CA直下のリーフ1枚。CertIDのSHA-1識別子は署名アルゴリズムと独立し、応答の署名はECDSA/SHA-256。更新側は保護ディレクトリで別ファイルに作成しrenameする。 [RFC 9190 §5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.4) · [OpenSSL status callback](https://docs.openssl.org/3.5/man3/SSL_CTX_set_tlsext_status_cb/) |
| [認可と保護成功通知の順序パッチ](../../scripts/step07c/freeradius-3.2.11-protected-success.patch) | Staplingだけを加えた初回試験では、未登録でも保護された `0x00` を観測した後にAccess-Rejectとなった。追加設定 `authorize_before_success = yes` ではTLS Finished後に登録ポリシーを評価し、許可時だけ `0x00` へ進める。PoCではクライアント証明書を必須とし、セッション再開を無効化する。登録ポリシーの仮想サーバーは許可・拒否を返す。NAS宛て属性は外側の最終応答で設定する。 [RFC 9190 §§2.5、5.6](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.5) |
| TLSとRADIUS | 両端をTLS 1.3、TLS_AES_128_GCM_SHA256、P-256、ECDSA/SHA-256に限定。端末はSAN照合、`ocsp=2`、匿名外部NAI。サーバーは `check_crl = yes`、`check_all_crl = yes`、有効なCRLと登録ポリシー。UDPでは `require_message_authenticator = yes`。登録識別子のCNは専用CAの試験データに限定する。 |
| 非機密証跡 | `linelog` に証明書検証後の登録判定を出す。MSKは対向比較の成否、EMSKは内部属性の存在と最終応答からの除去、EAP-Key-Nameは属性の長さを採る。鍵、RADIUS共有秘密、証明書シリアルやセッションIDの値は報告資料に採取しない。 |

作業時に行った操作と再実行コマンドは以下のとおり。QMP／ゲストシリアルは既存の作業overlayを対象とし、ネットワーク設定はラボゲスト内の専用名前空間に限定した。

| 操作 | 目的・結果 |
|---|---|
| `certificates.sh <新規のローカル証跡ディレクトリ>`、`sha256sum --strict -c SOURCES.sha256`、`xorriso -as mkisofs -R` | 試験CAで正常・失効・期限切れ・未登録のリーフとOCSP異常入力を生成し、配布物と一緒に読取り専用ISOで搬入。CA秘密鍵は媒体に含めない。 |
| `guest_command.py` でゲストの `umount`、`swap_bundle.py`、ゲストの `mount -o ro` | 同じ既存VMでビルド媒体と試験媒体を交換。書込み先には新規ディレクトリを使用。 |
| `bash build_freeradius3.sh <読取り専用媒体> <新規ビルド先> <専用OpenSSL prefix>` | configureで専用include/lib、RUNPATHと `--without-experimental-modules` を指定。 `make -j2`、`make install`、`radiusd -v`、`sha256sum`、`ldd` でビルドとリンク先を確認。 |
| `sudo bash freeradius3_probe.sh <読取り専用媒体> <FreeRADIUS prefix> <eapol_test> <専用OpenSSL prefix> <新規証跡先> [hostapd]` | 専用名前空間で `radiusd -C` と `radiusd -f`、RADIUS/UDP試験を実施。hostapd指定時はveth上の有線802.1Xと外部RADIUSモードを検証する。 |

### 実測結果

実行時刻は2026-12-03 10:47 UTC。バイナリはFreeRADIUS 3.2.11に上記の2パッチを適用したラボビルド。ビルド、専用prefixへのインストール、設定検査は終了0だった。

| 観測対象 | 実測 |
|---|---|
| `radiusd` SHA-256 | `e91fb52d0fea77e238bc9e50d858dff1f86fbdd7eb2d0c0e27edbb867a132dc5` |
| `rlm_eap_tls.so` SHA-256 | `c52546833212042642aef2483e1c937392459e15c1f4776273e2196c850d52cc` |
| 実リンク先 | `radiusd` は `/home/lab/step07c/openssl/lib/libssl.so.3` と同prefixの `libcrypto.so.3`。主な他の動的依存はlibtalloc、libpcre2-8、libcrypt、libcap、libc。 |
| 正常と復旧 · TLS-01／07／08 | 有効なstapleで保護成功 `0x00`、peerのACK、Access-Accept、EAP-Success、終了0。異常応答から有効な応答へ同一プロセス内で差し替えた後も成功。 |
| 失効・期限切れクライアント · TLS-03／04 | 各試行でAccess-Reject、EAP-Failure、終了252。保護成功なし。 |
| 正規未登録 · TLS-05 | 証明書を検証した後、構造化ログに `certificate=valid` と `registration=rejected`。Access-Reject、EAP-Failure、終了252。改修前に観測した保護成功の先行送出は再試験で消失。 |
| サーバーDNS名不一致 · TLS-02 | 端末の `Domain mismatch`、Access-Reject、EAP-Failure、終了252。 |
| OCSP応答欠落、期限切れ、別証明書、署名不正、`nextUpdate`欠落 · TLS-07 | 5ケースともAccess-Reject、EAP-Failure、終了252。期限切れは専用OpenSSLで検証時刻に期限超過していること、破損応答は別途署名失敗していることを確認した。 |
| Exporter／RADIUS属性 · TLS-08 | MSK由来のMPPE比較は正常・復旧とも一致1／不一致0。受信応答のEAP-Key-Nameは全長67オクテット（値65）。成功時にEMSK内部属性の存在を記録し、外側の応答前に除去した。鍵値の出力は無効。 |
| 有線hostapd外部RADIUSモード | Jammy内のvethで `ENABLE_NETWORK` 後に `EAP state=SUCCESS`、`TLSv1.3`、`TLS_AES_128_GCM_SHA256`、`tls_session_reused=0`。端末、NAS、サーバーは別プロセス。 |

プライベートの証跡は `run-07c-01/fr-build-check-04.json` と `run-07c-01/fr-final-result-05.json`。RADIUSゲストのシリアル経由で採取した。P-256／ECDSA-SHA256は両端の設定で限定した。別途、実配線のServerHelloでP-256を確認した。

### 4VM実配線での再試験

2026-12-03 11:03 UTCに、既存の4台をKVMで動かしたまま、A–S／B–S／S–RのUnix Socketを使った。A/Bは別々のクライアント証明書と秘密鍵で同時に明示開始した。Switchは `lan-a`・`lan-b` でhostapdを動かし、既存の専用S–R経路で `198.18.20.2:1812/UDP` へ要求した。一般通信のブリッジや転送を接続しない状態で試験した。

| 観測点 | 実測 |
|---|---|
| AとB | 両方のwpa_supplicant 2.12で `EAP state=SUCCESS`、`TLSv1.3`、`TLS_AES_128_GCM_SHA256`、`tls_session_reused=0`、試験終了0。 |
| Switch | Ubuntu 24.04で07-Bのビルド手順と既存の署名照合済み入力を使用。hostapd 2.12.1のSHA-256は `3f8662278ffb203fd43ed86735178be790ea88629268258659675a9cedb86c42`。両アクセスポートで802.1X認証成功、EAP Type 13を記録。 |
| RADIUS | 証明書検証・登録許可後のJSONLが2件。成功応答の内部EMSK確認も2件。 |
| A–S／B–S | 各リンクでEAPOL 14フレーム、EAP-Success各1。ServerHelloはいずれも `0x0304`、`0x1301`、key_share `0x0017`（P-256）。 |
| S–R | UDP/1812は24パケット。Access-Request 12、Access-Challenge 10、Access-Accept 2。 |
| 時計 | ホスト時刻に対するシリアル往復の推定区間。試験前のVM間差の上限は91.3 ms、試験後は89.3 ms。上限は各時点の最大上端と最小下端の差で算出した。 |

各ロールを [freeradius3_wired.sh](../../scripts/step07c/freeradius3_wired.sh) で起動した。RADIUS用の設定は、直前のループバック合格構成を新規ディレクトリに複製し、NASアドレス、待受、A/Bの登録を実配線用に変更した。A/Bは07-Bの既存バイナリを使い、診断用 `wpa_cli` だけを各ゲストの新規ソースコピーで再ビルドした。最初のSwitch起動では内蔵EAPなしのNAS専用ビルドが `eap_server` 項目を拒否した。外部RADIUSモードの既定値を使用するよう設定から当該行を除去し、再試験で両ポートの成功を確認した。役割別ISOを読み取り専用で搬入し、A/Bには各自のクライアント鍵だけを配置した。

エビデンスは `run-07c-01/fr-wired-retry-result.json`、各ゲストの専用ログ、およびQEMUのfilter-dump。pcapは公開用にEtherType・UDPポート・RADIUSコード・ServerHelloの数値のみを集計した。TLSのCertificateVerifyは暗号化区間なので、署名方式は設定とX.509の観測に基づき、wireからは独立に採取していない。

### 採用候補と受入条件

**第一候補はFreeRADIUS 3.2.11＋限定改修。** 承認済みのFreeRADIUS構成を保ち、TLS 1.3、直接署名のサーバー証明書に対する厳格なOCSP、クライアントCRL、保護成功の順序、登録判定、RADIUS属性を実測した。正式採用とSTEP 08移行はレビュー待ち。4系の初期化ガードとhostapd内蔵RADIUSは比較証跡として保持する。

- **保護された失敗通知。** 登録拒否では保護成功を抑止し、EAP-Failure／Access-Rejectを返した。登録拒否を理由とするTLS fatal alertは観測していない。OpenSSL 3.5の公開APIではTLS Finished後にアプリケーション任意のfatal alertを送る関数を確認できず、上流の `SSL_send_fatal_alert` は4.2での追加と記載される。RFC 9190 §2.1.4のfatal error経路の受入は保留し、上流連携と規格に合う拒否実装をレビューする。 [RFC 9190 §2.1.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-2.1.4) · [OpenSSL上流API履歴](https://docs.openssl.org/master/man3/SSL_send_fatal_alert/)
- **失効情報の運用。** 応答の取得・署名・原子的更新を担う定期処理、更新遅延や時計ずれ、応答切れからの復旧を運用条件で検証する。中間CAのあるプロファイルは全非アンカー証明書の失効確認・stapleが必要。現PoCの受入範囲は専用CA直下のリーフ1枚。 [RFC 9190 §5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.4)
- **残るTLS試験。** プロトコル不一致、サーバー証明書失効・期限切れ、CRL欠落・期限切れ、未信頼CAの端末、wire上の署名方式の独立採取は未実施。一般通信とControllerの許可・失効・異常遮断は[既存の試験仕様](level0_step06_test_specification.md)の別判定とする。
- **運用統合。** CNによる登録は閉鎖した試験CAのfixture。採用前に登録台帳の識別子、構造化試行ID、RADIUS／NAS／Controllerのセッション相関、パッチの継続保守と上流追随を審議する。
