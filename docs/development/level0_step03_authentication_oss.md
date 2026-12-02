# Level 0 STEP 03 — 認証OSS・依存ライブラリの追加調査

変更履歴（2026-12-02） — RFC 9190を基本プロファイルとする方針によりTLS 1.3を第一候補に変更。TLS 1.2はユーザー承認後の独立した互換性・切り分け試験に限定する。[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)

調査日：2026-12-02。Linux Bridge＋nftablesとOVS＋OpenFlowの承認済み比較は既存資料に記載。本書は両構成に共通する認証、Cアプリとの接続、ビルド依存の調査結果。以下の「確認」は公式配布ソースまたは仕様の静的確認を指す。設定値はPoC候補。ゲスト構築、ビルド、プロセス起動、通信試験は未実施。 [STEP 03のSwitch比較](level0_step03_oss_selection.md) · [STEP 02の設計](level0_step02_network_design.md) · [開発計画](level0_codex_plan.md)

## 1. 取得元と照合

| 調査対象 | 固定版・取得元 | 取得ファイルの実測SHA-256 |
|---|---|---|
| wpa_supplicant | [w1.fi公式 2.11](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) | `912ea06f74e30a8e36fbb68064d6cdff218d8d591db0fc5d75dee6c81ac7fc0a` |
| hostapd | [w1.fi公式 2.11](https://w1.fi/releases/hostapd-2.11.tar.gz) | `2b3facb632fd4f65e32f4bf82a76b4b72c501f995a4f62e330219fe7aed1747a` |
| FreeRADIUS | [公式リポジトリのタグ release_3_2_11](https://github.com/FreeRADIUS/freeradius-server/tree/release_3_2_11)（TLS 1.3処理の調査候補。サーバーstaplingは未確認） | `505be573964cec270a9ae1b6d04f57581aa173f2dd48a2d24a8054e89bac3bdb` |
| FreeRADIUS | [公式リポジトリのタグ release_3_2_7](https://github.com/FreeRADIUS/freeradius-server/tree/release_3_2_7)（前回比較の照合点） | `ebb906a236a8db71ba96875c9e53405bc8493e363c3815af65ae829cb6c288a3` |
| libnftnl | [Netfilter公式 1.2.6](https://netfilter.org/projects/libnftnl/files/libnftnl-1.2.6.tar.xz) | `ceeaea2cd92147da19f13a35a7f1a4bc2767ff897e838e4b479cf54b59c777f4` |

上記は取得したバイト列の指紋。上流の署名検証、採用する配布パッケージの署名・ハッシュは未確認。hostapd 2.11公式アーカイブの `src/common/wpa_ctrl.h`、`src/drivers/driver_wired.c`、`src/ap/ieee802_1x.c`、`src/ap/sta_info.c`、`hostapd/ctrl_iface.c` のGit blob IDを前回参照した固定タグと比較し、5件すべて一致した。両公式アーカイブの `src/common/wpa_ctrl.h` も `cmp` で一致した。本書のwpa_supplicantのコマンド・状態調査には公式アーカイブを使用した。 [公式配布一覧](https://w1.fi/releases/) · [前回比較の参照タグ](https://github.com/Yamatohimemiya/hostapd/tree/v2.11)

## 2. wpa_supplicant 2.11

### 2.1 認証開始・停止

Cアプリは各端末上のwpa_supplicantのUnix制御ソケットへ直接接続し、メニューの開始・停止を `LOGON`・`LOGOFF` に対応させる案。開始は選択済みの有線プロファイル、EAPOL状態機械、有効なポートが前提。メニューはコマンド受理から認証完了までを別の状態として表示する。停止要求時はアプリからの一般通信を止め、Supplicantの状態とSwitchによる転送許可の解除をそれぞれ確認する。起動直後から手動開始を必須にする場合、監視側が接続する前にも認証が始まり得るため、試験用リンクまたはSwitchの認証受付を閉じた状態で初期化し、`LOGOFF` と状態確認後にリンクを有効にする案をPoCで確認する。 [公式ソース配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [公式制御インターフェース資料](https://w1.fi/wpa_supplicant/devel/ctrl_iface_page.html)

| コマンド | 2.11の処理経路と有線構成での判断 |
|---|---|
| `LOGON` | `wpa_supplicant/ctrl_iface.c` → `eapol_sm_notify_logoff(wpa_s->eapol, false)`。userLogoffを解除しstartWhenを0にしてEAPOL状態機械を進める。有線の開始候補。既に認証済みの状態から必ず新規EAPを発生させる操作としては扱わない。 |
| `LOGOFF` | 同じ関数へtrueを渡す。PAEのLOGOFF状態でEAPOL-Logoff送信処理を呼び、ローカルのポートをUnauthorizedにする。送信には状態機械側の条件もあり、対向受信・Switchの一般転送許可解除・完了時刻は別途観測する。 |
| `ENABLE_NETWORK <id>` | パーサがプロファイルIDを解決し、`wpa_supplicant_enable_network(wpa_s, ssid)` が無効フラグを解除する。条件により再選択・スキャン要求を行う。有線プロファイル管理に利用できる実装経路。既存のuserLogoffを解除する操作や、認証開始の保証として採用しない。 |
| `DISABLE_NETWORK <id>` | `wpa_supplicant_disable_network(wpa_s, ssid)` がプロファイルを無効化し、現在のプロファイルならdeauthenticate経路も呼ぶ。wire上のEAPOL-Logoff、virtioのcarrier変化、Switchの遮断は独立して確認する。有線での運用効果はPoC待ち。 |
| `… all` | ENABLE/DISABLEの対象が全プロファイルになる。通常メニューでは現在のポート・プロファイルを特定し、誤操作の範囲を限定する。 |

### 2.2 API、イベント、状態取得

| 公式配布ソース内の位置 | 正式な関数定義と契約 |
|---|---|
| `src/common/wpa_ctrl.h` / `wpa_ctrl.c` | `struct wpa_ctrl *wpa_ctrl_open(const char *ctrl_path)` は接続ハンドルまたはNULL。`int wpa_ctrl_attach(struct wpa_ctrl *ctrl)` は0、−1、−2（タイムアウト）。`int wpa_ctrl_request(struct wpa_ctrl *ctrl, const char *cmd, size_t cmd_len, char *reply, size_t *reply_len, void (*msg_cb)(char *msg, size_t len))` は同じ戻り値。引数例は `cmd="LOGON"`、長さ5、応答バッファ容量を `*reply_len` に指定し、要求専用口の `msg_cb=NULL`。返った長さで `OK`、`FAIL`、`UNKNOWN COMMAND` を判定。`int wpa_ctrl_recv(struct wpa_ctrl *ctrl, char *reply, size_t *reply_len)` は成功0、失敗−1。`int wpa_ctrl_get_fd(struct wpa_ctrl *ctrl)` のfdを監視し、終了時は `void wpa_ctrl_close(struct wpa_ctrl *ctrl)`。 |
| `wpa_supplicant/ctrl_iface.c` | `char *wpa_supplicant_ctrl_iface_process(struct wpa_supplicant *wpa_s, char *buf, size_t *resp_len)` は内部ディスパッチ。応答バッファと長さを返し、確保失敗時はNULL。各ENABLE/DISABLEの内部ハンドラは `static int …(struct wpa_supplicant *wpa_s, char *cmd)`、処理成功0・不正ID等で−1。 |
| `src/eapol_supp/eapol_supp_sm.c` | `void eapol_sm_notify_logoff(struct eapol_sm *sm, bool logoff)`。false/trueで開始・停止の入力。NULLなら何もしない。`int eapol_sm_get_status(struct eapol_sm *sm, char *buf, size_t buflen, int verbose)` は書き込んだ長さ。verboseの候補は1。 |
| `wpa_supplicant/wpa_supplicant.c` | `void wpa_supplicant_enable_network(struct wpa_supplicant *wpa_s, struct wpa_ssid *ssid)` と `void wpa_supplicant_disable_network(struct wpa_supplicant *wpa_s, struct wpa_ssid *ssid)`。項目へのポインタまたは全件を表すNULL。Cアプリはこれら内部関数を直接呼ばない。 |

認証イベントは `src/eap_peer/eap.c` および `src/common/wpa_ctrl.h` で確認。監視口で `CTRL-EVENT-EAP-STARTED`（EAP開始）、`CTRL-EVENT-EAP-METHOD`（方式選択、IETF EAP-TLSはタイプ13）、`CTRL-EVENT-EAP-SUCCESS`、`CTRL-EVENT-EAP-FAILURE` を受ける。証明書異常の診断候補は `CTRL-EVENT-EAP-TLS-CERT-ERROR`。イベントが出ない場合もタイムアウト・ソケット切断として扱う。`STATUS`／`STATUS-VERBOSE` の `wpa_state`、`Supplicant PAE state`、`suppPortStatus`、EAP状態・方式を読戻す。項目の出力条件と遷移順はPoCで固定する。サーバーでの許可結果とSwitchでの転送適用は、各ノードの別のエビデンスと照合する。 [公式ソース配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [RFC 5216](https://www.rfc-editor.org/rfc/rfc5216.html)

### 2.3 設定候補

| 設定ファイル・場所 | 値候補と根拠 |
|---|---|
| `wpa_supplicant/.config` | `CONFIG_DRIVER_WIRED=y`、`CONFIG_IEEE8021X_EAPOL=y`、`CONFIG_EAP_TLS=y`、`CONFIG_CTRL_IFACE=y`、`CONFIG_TLS=openssl`。実NICと不要な無線ドライバの有無はビルド記録で確認。 |
| ゲスト内 `wpa_supplicant.conf` | `ctrl_interface=DIR=/run/level0/wpa GROUP=<専用グループ>`、`ap_scan=0`、`update_config=0`。プロセス起動時に有線ドライバ `-D wired` と対象IF `-i access0` を指定。 |
| `network={…}` | `key_mgmt=IEEE8021X`、`eap=TLS`、`eapol_flags=0`（動的WEP鍵を要求しない）、`identity="node-a"` または `"node-b"`、`ca_cert`、`client_cert`、`private_key` はゲスト用パス、`domain_match="radius.level0.test"` を証明書のDNS SANと一致させる。初回PoCはTLS 1.3を限定。 `phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"` とFreeRADIUSの設定を照合する。試験構成でサーバーstaplingを確認した後、端末は `ocsp=2` を評価する。 |
| Switch側 `hostapd.conf` | `driver=wired`、`ieee8021x=1`、`eap_server=0`、`auth_server_addr=198.18.20.2`、`auth_server_port=1812`、`own_ip_addr=198.18.20.1`、アクセスごとの `interface` と `ctrl_interface`。共有秘密はゲスト内の権限制限済み設定に保持。 |

設定根拠は2.11公式配布物の各サンプルと実装。TLS 1.3の設定値、RFC 9190の必須条件と確認済みの範囲は[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)に記載。 [wpa_supplicant公式配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [hostapd公式配布](https://w1.fi/releases/hostapd-2.11.tar.gz) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html)

## 3. FreeRADIUS 3.2.11

### 3.1 要求から応答まで

| 段階・ソース | 確認した定義・戻り値と経路 |
|---|---|
| 受信・検証 / `src/main/listen.c`、`src/lib/radius.c` | `static int auth_socket_recv(rad_listen_t *listener)` は受信要求の受付結果（1/0）。UDPリスナーから `RADIUS_PACKET *rad_recv(TALLOC_CTX *ctx, int fd, int flags)` に進む。戻り値はパケットまたはNULL。クライアントと要求を照合し、`int rad_verify(RADIUS_PACKET *packet, RADIUS_PACKET *original, char const *secret)`（定義に `RADIUSV11_UNUSED` 注記）、`int rad_decode(RADIUS_PACKET *packet, RADIUS_PACKET *original, char const *secret)` は成功0・失敗時は負の値。受信Access-Requestの `original=NULL`。 |
| 認証ディスパッチ / `src/main/auth.c`、`src/modules/rlm_eap/rlm_eap.c` | `int rad_authenticate(REQUEST *request)` は認証パスの処理結果を返す。EAPの `mod_authorize` と `mod_authenticate` は `static rlm_rcode_t …(void *instance, REQUEST *request)`。戻り値はモジュール結果（OK、HANDLED、REJECT等）。EAP-MessageとStateを使ってEAPの往復を処理する。 |
| EAP-TLS / `src/modules/rlm_eap/types/rlm_eap_tls/rlm_eap_tls.c`、`libeap/eap_tls.c` | `static int mod_session_init(void *type_arg, eap_handler_t *handler)` は開始成功1・失敗0。`static int mod_process(void *type_arg, eap_handler_t *handler)` は処理成功・継続と失敗を1/0で返す。 `fr_tls_status_t eaptls_process(eap_handler_t *handler)` がフラグメント、TLS処理と成功・失敗・継続を区別する。 `type_arg` は内部モジュール設定、`handler` は要求とEAP状態を保持。 |
| 証明書 / `src/main/tls.c` | `int cbtls_verify(int ok, X509_STORE_CTX *ctx)` はOpenSSLから検証途中の結果とコンテキストを受け、続行1・拒否0。信頼チェーンや期限等のOpenSSL側の検証結果、証明書の深さ・属性、設定された追加チェックを扱う。EAP-TLSモジュールはクライアント証明書要求を既定で有効にする。 `configurable_client_cert=no` を候補とし、動的に省略できる構成を避ける。 |
| 応答 / `src/modules/rlm_eap/eap.c`、`src/main/auth.c`、`src/lib/radius.c` | `rlm_rcode_t eap_compose(eap_handler_t *handler)` はEAP結果とRADIUS応答を組み立て、モジュール結果を返す。継続はAccess-Challenge、成功・失敗はAccess-Accept/Rejectの生成経路へ進み、最終応答は認可とpost-auth処理も反映する。 `int rad_send(RADIUS_PACKET *packet, RADIUS_PACKET const *original, char const *secret)` は応答、元要求、クライアント共有秘密を受け、送信結果または負のエラーを返す。パケット破棄・無応答はAccess-Rejectとは別に扱う。 |

外部Cアプリが呼ぶ認証APIは設けず、サーバーを独立プロセスとして扱う。上の関数は処理追跡用。 [受信](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/listen.c) · [認証](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/auth.c) · [EAPモジュール](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/rlm_eap.c) · [TLS検証](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [応答構成](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/eap.c)

### 3.2 起動・監視・構造化結果

- 起動は `posix_spawn`（実行ファイルと引数配列を直接指定、成功0／失敗はエラー番号）で `<prefix>/sbin/radiusd -f -d <raddb>` を実行する案。配布バイナリ名は環境により `freeradius`。子PIDを `waitpid` で監視（PID、WNOHANGで0、エラー−1）、対象子に `SIGTERM` を送り終了を回収する。構築時の診断候補は `-C -d <raddb>`。起動成功、設定読込、UDP受付可、EAP-TLS成立を別に判定する。 [radiusdの引数処理](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/radiusd.c) · [POSIX spawn](https://pubs.opengroup.org/onlinepubs/9799919799/functions/posix_spawn.html) · [POSIX waitpid](https://pubs.opengroup.org/onlinepubs/9799919799/functions/wait.html)
- `linelog` の専用インスタンスを通常の `post-auth` と `Post-Auth-Type REJECT` に接続し、権限制限付きファイルへ1行1件を出力する候補。公式例の `reference="messages.%{%{reply:Packet-Type}:-default}"`、`messages.Access-Accept`・`messages.Access-Reject` を使い、日時、応答コード、NASポート、許可した文字集合に収まる試験IDと端末識別子、必要な範囲の理由コードを列にする。相手入力をそのままJSONに展開せず、C側が列・長さを検証し構造化する。内部実装は `src/modules/rlm_linelog/rlm_linelog.c` の `static rlm_rcode_t mod_do_linelog(void *instance, REQUEST *request)` で、記録・対象なし・エラーをモジュール結果で返す。Cアプリは記録出力を読み、ファイル更新・ローテーション・行欠落を扱う。ポリシー拒否と証明書拒否を区別できる属性・分岐、拒否経路の順序、ログ応答コードと実際の送信の一致をPoCで確認する。RADIUS Identifier単体で認証試行を同定しない。無応答はNAS側のタイムアウトとプロセス状態で判断。 [linelog実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_linelog/rlm_linelog.c) · [固定版linelogサンプル](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/linelog) · [固定版virtual server設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/sites-available/default)

### 3.3 設定候補

| ファイル | 値候補と根拠 |
|---|---|
| `raddb/clients.conf` | 許可NAS `ipaddr=198.18.20.1`、`secret` は保護されたゲスト設定、`require_message_authenticator=yes`、`limit_proxy_state=yes`。両端のMessage-Authenticator生成・検証と、設定の実効値を確認する。 |
| `raddb/sites-available/level0` | `listen` 節で `type=auth`、`ipaddr=198.18.20.2`、`port=1812` を個別行で設定。 `authorize`／`authenticate` にEAPを組み込み、`post-auth`で専用ログ。CAに属する有効な証明書の検証と、許可済み端末かの判定を分ける。 |
| `raddb/mods-available/eap` | `default_eap_type=tls`、`tls-config tls-common` に `ca_file`、`certificate_file`、`private_key_file`。サーバー証明書には所定のDNS SAN。 `tls` 節の `tls=tls-common` と `configurable_client_cert=no` を候補とする。 `tls_min_version="1.3"`、`tls_max_version="1.3"`、`cipher_suites="TLS_AES_128_GCM_SHA256"`、`group_list="prime256v1"`、`sigalgs_list="ecdsa_secp256r1_sha256"`、`cache { enable=no }`。利用しないEAPタイプは有効化範囲から外す。CRLとサーバーstaplingを別々に検証する。 |
| 証明書に基づく認可 | `tls` の `virtual_server` で検証済み証明書属性を照合する案。発行元とシリアル等を許可登録に結合する。実際に参照可能な属性名、同一性確認の条件、拒否ログへの理由搬送はPoC待ち。EAP Identity単独を端末本人の証拠にしない。 |

[固定版EAP設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/eap) · [固定版NAS設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/clients.conf) · [FreeRADIUSセキュリティ告知](https://www.freeradius.org/security/)

## 4. OpenSSLとゲストごとの依存

### 4.1 OpenSSL呼び出し

| 利用元 | 確認した主要経路 |
|---|---|
| hostap 2.11 | `src/crypto/tls_openssl.c` の `SSL_new`、`SSL_set_verify` と `tls_verify_cb`、`SSL_CTX_load_verify_locations`、`SSL_connect`、`SSL_read`、`SSL_write`。SupplicantはCAに加えて実装側で `domain_match` を評価する。hostapdの同じTLSバックエンドはローカルEAPサーバー等で利用可能。外部RADIUSへのEAP中継時の依存は有効なビルド構成で確認する。 [公式hostap配布一覧](https://w1.fi/releases/) |
| FreeRADIUS 3.2.11 | `src/main/tls.c` の `SSL_CTX_new`、`SSL_CTX_set_verify(ctx, verify_mode, cbtls_verify)`、`SSL_set_accept_state`、`SSL_read` と `BIO_write`。 `X509_STORE_CTX_get_error` で検証エラーを取得。 `src/modules/rlm_eap/libeap/mppe_keys.c` に `SSL_export_keying_material` の呼び出しがある。鍵素材をアプリのログに渡す設計は採らない。 [TLS実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [EAP鍵導出実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/libeap/mppe_keys.c) |
| OVS 3.3.5 | `lib/stream-ssl.c` の `SSL_new`、`SSL_CTX_load_verify_locations`、`SSL_CTX_set_verify`、`SSL_connect`／`SSL_accept`、`SSL_read`／`SSL_write` はTLS付き制御接続の経路。比較案のローカルUnixソケットではこのTLS経路を必要としない。配布バイナリのリンク依存は別途確認。 [OVS固定版TLS実装](https://github.com/openvswitch/ovs/blob/v3.3.5/lib/stream-ssl.c) |
| Linux Bridge・nf_tables・Netlink各ライブラリ、Controller | L2転送とローカルNetlink・Unix IPCにはOpenSSL APIを使わない。認証・証明書検証は上記のOSSが担当。実際のバイナリの間接依存はビルド時に照合する。 |

主要シグネチャは次のとおり。ここでの引数はOSS内部への候補値で、Cアプリの直接実装対象から外す。

| OpenSSL API | 引数と戻り値 |
|---|---|
| `SSL_CTX *SSL_CTX_new(const SSL_METHOD *meth)`、`SSL *SSL_new(SSL_CTX *ctx)` | TLSメソッド／作成済みコンテキストを渡し、ハンドルまたはNULL。 |
| `int SSL_CTX_load_verify_locations(SSL_CTX *ctx, const char *CAfile, const char *CApath)` | CA PEMのパス、ディレクトリを使わない場合のCApathはNULL。1成功、0失敗。 |
| `void SSL_CTX_set_verify(SSL_CTX *ctx, int mode, SSL_verify_cb callback)`、`void SSL_set_verify(SSL *s, int mode, SSL_verify_cb callback)` | 証明書検証モードとコールバック。サーバーのクライアント証明書必須時はPEERとFAIL_IF_NO_PEER_CERTの組み合わせを確認。コールバックは `int(int preverify_ok, X509_STORE_CTX *x509_ctx)`。 |
| `int SSL_connect(SSL *ssl)`、`int SSL_read(SSL *ssl, void *buf, int num)`、`int SSL_write(SSL *ssl, const void *buf, int num)` | connect成功1、read/write成功時は正のバイト数。失敗または再試行は `int SSL_get_error(const SSL *ssl, int ret)` で区別。 |
| `int SSL_export_keying_material(SSL *s, unsigned char *out, size_t olen, const char *label, size_t llen, const unsigned char *context, size_t contextlen, int use_context)` | 長さ・ラベル・コンテキストはEAP-TLSモジュールと規格に従い、1が成功。その他は失敗として扱う。 |

[OpenSSL 3.5 APIヘッダ](https://github.com/openssl/openssl/blob/openssl-3.5.10/include/openssl/ssl.h.in) · [検証API](https://docs.openssl.org/3.5/man3/SSL_CTX_set_verify/) · [3.0移行ガイド](https://docs.openssl.org/3.0/man7/migration_guide/)

### 4.2 ビルド・リンク候補

| ゲスト | ビルド候補と互換性の確認点 |
|---|---|
| A/B · AlmaLinux 8系 | GCC、make、pkgconf、`openssl-devel` を候補とする。8.10の配布系は1.1.1kにセキュリティ修正をバックポートしている。2.11ソースのOpenSSLバックエンドを、この配布ヘッダと動的ライブラリでビルド・起動し、EAP-TLSを確認する。無線・D-Busを有効にする場合の追加依存は選択した機能ごとに記録。 [AlmaLinux OpenSSL更新例](https://errata.almalinux.org/8/ALSA-2026-103486.html) |
| Switch · Ubuntu 24.04 | `build-essential`、`pkg-config`、必要時 `libssl-dev`（配布版3.0.13系列）、構成Aの `libmnl-dev` と任意の `libnftnl-dev`、構成BのPython・選択ビルドに応じたOVSの追加依存。hostapdのwired構成とnl80211入り配布構成の依存を分けて確認する。 [Ubuntu OpenSSL更新例](https://ubuntu.com/security/notices/USN-8625-1) · [OVSビルド要件](https://github.com/openvswitch/ovs/blob/v3.3.5/Documentation/intro/install/general.rst) |
| RADIUS · Ubuntu 22.04 | `build-essential`、`pkg-config`、`libssl-dev`（配布版3.0.2系列）、`libtalloc-dev`、`libpcre3-dev`等は候補。3.2.11のconfigure結果とモジュール選択で必須パッケージを確定する。EAP-TLSプラグイン、サーバー本体、共有OpenSSLのABIを同時に確認。 [3.2.11 configure.ac](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/configure.ac) · [Ubuntu OpenSSL更新例](https://ubuntu.com/security/notices/USN-8625-1) |

第一候補は配布元が保守するOpenSSLへの動的リンク。更新をOSのパッケージ管理で追跡できる。専用ライブラリが必要な場合の比較点は上流LTSの **3.5.10**（2026-12-01公開）。ゲスト内の専用prefixに分離し、ヘッダ・リンク先・実行時ローダー・providerのロード元が揃うことを確認する。OS標準のファイルは上書きしない。静的リンクはビルド時に版を固定できる一方、修正時に利用バイナリの再ビルドが必要で、動的モジュールを使うFreeRADIUSやOpenSSL 3のproviderを含めて確認が要る。OpenSSL 1.1.1と3.xはABI互換を仮定せず、3.xのprovider・非推奨API・ディストリビューション暗号ポリシー差も試験する。各組のビルドと相互運用結果は未測定。 [OpenSSL提供元](https://openssl-library.org/source/) · [3.5.10の公開日](https://www.openssl-library.org/news/timeline/) · [3.5.10ビルド資料](https://github.com/openssl/openssl/blob/openssl-3.5.10/INSTALL.md)

### 4.3 Netlink関連ライブラリ

| ライブラリ | 固定参照・役割・適用範囲 |
|---|---|
| libnl | [上流3.7.0](https://github.com/thom311/libnl/tree/libnl3_7_0)を比較基準。コア、route、Generic Netlinkに分かれる。hostapのnl80211や将来のLinux MACsecドライバが使う候補。公式hostap 2.11の `src/drivers/drivers.mak` と `driver_wired.c` 上、有線packet socket経路そのものの要件ではない。C側はrtnetlinkを直接扱う設計との比較対象。 [libnl公式](https://www.infradead.org/~tgr/libnl/) |
| libmnl | 1.0.5。Netlinkのソケット・属性・コールバックの低水準API。Aの `NETLINK_NETFILTER` とACK受信に使う候補。 `struct mnl_socket *mnl_socket_open(int bus)` に `NETLINK_NETFILTER` を渡し、ハンドルまたはNULL。 [固定版API資料](https://www.netfilter.org/projects/libmnl/doxygen/html/group__socket.html) |
| libnftnl | 1.2.6公式ソース。nf_tablesのルール・集合等をNetlink属性に変換する。 `struct nftnl_set_elem *nftnl_set_elem_alloc(void)` は要素またはNULL。`void nftnl_set_elem_nlmsg_build_payload(struct nlmsghdr *nlh, struct nftnl_set_elem *e)` は要素を既存ヘッダにシリアライズする。集合更新の全体は集合名・キー・バッチ・ACKと合わせて構成する。Aの直UAPI案に対する任意の依存。 [公式固定版](https://netfilter.org/projects/libnftnl/files/libnftnl-1.2.6.tar.xz) |
| libnftables | nftables 1.0.9を比較基準。テキスト／JSONとカーネルUAPIの間の高水準ライブラリ。候補APIは `struct nft_ctx *nft_ctx_new(uint32_t flags)`（コンテキスト／NULL）、`int nft_run_cmd_from_buffer(struct nft_ctx *nft, const char *buf)`（0成功、負値失敗）。プロセス起動を伴わず使えるが、Aの直UAPI＋libmnl案では依存しない。固定版の候補APIを採用する場合はヘッダとJSON出力をPoC前に照合する。 [nftables公式](https://www.netfilter.org/projects/nftables/) · [ソース](https://git.netfilter.org/nftables/tree/include/nftables/libnftables.h?h=v1.0.9) |

構成Bの外部ControllerはOVSDBとOpenFlowを境界にするため、これら4ライブラリを転送ルール操作には直接使わない。OVSカーネルデータパスとのGeneric Netlinkはovs-vswitchd側の責務。 [既存Switch比較](level0_step03_oss_selection.md)

## 5. セキュリティ修正状況とPoCで残す項目

| 対象 | 2026-12-02時点で確認した状況 |
|---|---|
| hostap 2.11 | 2.11は公式ソース照合点。公式配布一覧に後続版2.12.1がある。上流告知とディストリビューションのwpaセキュリティ情報を照合し、採用版のパッチと有線ビルドでの該当性を確定する。2.11無修正ビルドの採用は保留。 [上流配布](https://w1.fi/releases/) · [上流告知](https://w1.fi/security/) · [Ubuntu wpa CVE一覧](https://ubuntu.com/security/cves?package=wpa) |
| FreeRADIUS | 上流は2026-11-25に複数の修正を含む3.2.11／3.0.29への更新を推奨。3.2.7は構築候補から外し、3.2.11をTLS 1.3の技術調査候補とする。RFC 9190合格構成の採用はサーバーstapling等の確認を要する。CVE-2024-3596の対策としてNASとサーバーのMessage-Authenticator処理と設定値を確認する。 [上流告知](https://www.freeradius.org/security/) · [Ubuntu CVE-2024-3596](https://ubuntu.com/security/CVE-2024-3596) |
| OpenSSL | 上流の通常サポートでは1.1.1・3.0は終了し、3.5 LTSは2030-04-08まで。AlmaLinux・Ubuntuの配布ビルドは上流番号だけで判定せず、対象リポジトリの更新番号と告知で照合。専用版は3.5.10を比較点とし、構築時に後続更新と署名を再確認する。 [上流サポート方針](https://openssl-library.org/policies/releasestrat/) · [上流脆弱性一覧](https://openssl-library.org/news/vulnerabilities/) |
| Linux・OVS・Netlink関連 | Switch比較の各固定版はソース照合点。OVS 3.3.5には後続のパッチ版がある。ゲストのカーネルABI、OVS、libnl、libmnl、libnftnl、nftablesの実パッケージと修正一覧の対応は未確定。PoCのパッケージ固定前に上流と配布元の告知・changelogを照合する。 [OVS公式リリース](https://www.openvswitch.org/download/) · [Netfilter公式リリース](https://www.netfilter.org/projects/nftables/) · [Ubuntuセキュリティ告知](https://ubuntu.com/security/notices) |

| 検証 | 確認内容と判定根拠 |
|---|---|
| AUTH-01 · 開発STEP 07・08 | 初期未認証、メニュー開始、停止、再開始、リンク再接続で4コマンドの応答・状態・イベント・pcapを照合。有線でのENABLE/DISABLEの影響、意図しない起動時認証、Logoff受信とSwitchの遮断は個別判定。 |
| AUTH-02 · STEP 08・09 | 正規・不正証明書、サーバー名不一致、期限切れ、有効な証明書のポリシー拒否、サーバー停止を区別。Access-Accept/Reject/無応答、linelogの列と拒否理由、NASとSupplicantの状態、Switchの実ルールを同じ試行に関連づける。 |
| AUTH-03 · STEP 07・08 | ゲストごとに採用版、配布パッチ、SHA-256、実ビルドフラグ、動的リンクとproviderを確認。TLS 1.3の版・suite・group、保護成功、Exporterと失効を先に評価する。[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)のTLS13-01〜05を参照。 |
| AUTH-04 · STEP 07・11 | FreeRADIUSの起動・終了、UDP受付、異常終了の監視、専用ログのアクセス権・ローテーション・欠測の扱いを確認。 |

残る判断は、hostapの構築版、OpenSSLと依存パッケージの実版、試験開始時のSupplicant初期化手順、認可・失効の条件、ログの試行IDと保持方法。関連はSEC-01・03〜05、FUNC-02〜04・06、OPEN-03〜06。理解度レビューでは、LOGONとプロファイルの有効化の違い、およびAccess-AcceptとSwitchでの許可適用を別々に確認する理由を扱う。回答・評価・補足はレビュー後に記録する。
