# Level 0 STEP 06 — 設定・ビルド仕様

状態：レビュー案。調査日：2026-12-02（JST）。以下はSTEP 07以降のための手順と設定候補。調査用の公開ソース取得と静的照合のみ実施。ゲスト構築、実行ファイルのビルド、サービス設定、VM起動は未実施。 [STEP 02](level0_step02_network_design.md) · [TLS 1.3調査](level0_step03_tls13_profile.md) · [詳細設計](level0_step06_detailed_design.md) · [試験仕様](level0_step06_test_specification.md)

## 1. RFC 9190：OCSP staplingの実現性と選定条件

RFC 9190 §5.4は双方で信頼アンカーを除く各証明書の失効確認を必須とし、TLS 1.3を扱うEAP-TLSサーバーにはCertificate Status Requestの実装を求める。peerがstaplingで確認する場合に、有効なstatusがない対象証明書を許可しない。クライアント証明書を検証する側のOCSP照会は、サーバー証明書をpeerへstapleする処理とは別。 [RFC 9190 §5.4](https://www.rfc-editor.org/rfc/rfc9190.html#section-5.4) · [RFC 8446 §4.4.2.1](https://www.rfc-editor.org/rfc/rfc8446.html#section-4.4.2.1)

| 選択肢 | 固定版で確認した根拠と制約 | 位置づけ |
|---|---|---|
| FreeRADIUS 3.0.29／3.2.11安定系列 | 3.0.29公式tarballと3.2.11公式タグの `src/main/tls.c`、`raddb/mods-available/eap` と関連ソースを静的に確認。peer証明書のCRL／OCSP設定はある。両固定版で、EAPサーバー証明書をTLS status callbackへ登録・挿入する処理を確認できなかった。3.2.11のTLS 1.3、保護成功通知、Exporterのみから準拠を判定できない。調査日時点の公式安定リリース一覧で代替の対応済み安定版を確認できていない。 | 既存RADIUS候補のまま保留。3.2.11は閉鎖した経路での技術調査に利用できるが、合格構成とはしない。 [公式リリース一覧](https://github.com/FreeRADIUS/freeradius-server/releases) · [3.2.11 TLSソース](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c) · [3.0.29 TLSソース](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_0_29/src/main/tls.c) |
| FreeRADIUS 4.0-alpha1 | 公式alpha1の `src/lib/tls/ctx.c` にOCSPヘッダが利用でき、`staple.enable` が真のときの `SSL_CTX_set_tlsext_status_cb(ctx, fr_tls_ocsp_staple_cb)`、`src/modules/rlm_ocsp/ocsp.c` に `SSL_set_tlsext_status_ocsp_resp` での挿入経路を確認。4系開発文書には `namespace = tls` と `staple certificate` がある。alpha1と開発文書の設定互換、TLS 1.3の実送信、応答鮮度・中間CA、属性・ログの互換は未確認。stableとして扱わない。 | **承認を得た隔離PoCで先に比較する案**。既存の外部RADIUS構成を維持しながら上流実装を評価できる。古いalphaを稼働版として選ぶのでなく、PoC開始前に現行の固定コミットまたは署名済み版を決め、セキュリティ修正と互換性を再確認。 [上流alpha告知](https://www.freeradius.org/4.0/alpha.html) · [公式配布](https://www.freeradius.org/ftp/pub/freeradius/) · [4系開発文書](https://www.freeradius.org/documentation/freeradius-server/4.0.0/reference/raddb/mods-available/eap.html) |
| 他OSS：hostapd 2.12.1の内蔵EAP＋RADIUSサーバーをRADIUS VMで使用 | 公式tarballの `hostapd/hostapd.conf`、`src/ap/authsrv.c`、`src/crypto/tls_openssl.c` で `ocsp_stapling_response` とOpenSSL status callbackを確認。SwitchのhostapdはNASのまま。RADIUS VM側のhostapd内蔵サーバーは別プロセスの候補。TLS 1.3 wire挙動、RADIUSクライアント証明書失効、登録ポリシー、構造化結果、相互運用を要確認。OpenSSL経路でmulti設定名が存在するだけでは全チェーン送出の根拠にならない。 | 4系と同じ受入ケースを満たせるか比較する代替案。既存のFreeRADIUS設定・linelogと互換でなく、運用・監視設計の見直しを要する。 [公式2.12.1配布](https://w1.fi/releases/hostapd-2.12.1.tar.gz) · [hostap公式資料](https://w1.fi/) |
| 3.2.11への限定改修 | 選択したサーバー証明書に対応する署名済みstatusを既存OpenSSLのサーバー側callbackへ接続する案。候補は直接署名の非アンカー1枚に限定したラボ設定。失効情報の取得・更新、発行者との結合、欠落・古い応答・読み込み失敗、更新時の競合、将来のチェーン追加を試験する。暗号・認証の自作は伴わない。 | stableの設定と監視を維持できる可能性があるが、パッチの安全性評価・保守が必要。上流への照会と差分レビュー、ユーザー承認後のみ検討。 [OpenSSL status callback](https://docs.openssl.org/3.5/man3/SSL_CTX_set_tlsext_status_cb/) |

初回PoCの候補は、直接署名の非アンカー1枚、端末 `ocsp=2`、サーバー側はクライアント用ローカルCRLで全対象を検証する。中間CAを採る場合は複数ステープルまたはチェーン全体の失効を確認する構成を再レビューする。OpenSSLの複数OCSP応答APIは3.6で追加されたが、OSS自身がその経路を使うことや版の保守状況も必要。TLS 1.3不成立時は失敗段階・観測・代替を提示し、承認まで採用OSSとバージョン制限を変更しない。TLS 1.2は承認のある独立試験だけに使う。 [OpenSSL複数応答API仕様](https://docs.openssl.org/3.6/man3/SSL_CTX_set_tlsext_status_cb/) · [RFC 6960](https://www.rfc-editor.org/rfc/rfc6960.html)

## 2. 配布物台帳・依存関係

SHA-256実測は参照したファイルの識別子。署名検証済みの意味は持たない。公式署名または署名付きリポジトリで、信頼済み鍵の完全な指紋・対象版・アーカイブの名称・SHA-256・検証結果・OSアーキテクチャ・差分を台帳化する。検証ファイルと公開鍵を別々に確認。採用アーカイブが違う場合は再計算する。空欄を推定で埋めず、未固定の配布物を構築に使用しない。

| 配布候補 | 取得元・署名 | 参照SHA-256または未固定範囲 |
|---|---|---|
| hostap 2.11（API照合）／2.12.1または配布修正版（採用候補） | [公式アーカイブ・.asc](https://w1.fi/releases/) またはゲスト署名付きリポジトリ | wpa_supplicant 2.11 `912ea06f74e30a8e36fbb68064d6cdff218d8d591db0fc5d75dee6c81ac7fc0a`。hostapd 2.11 `2b3facb632fd4f65e32f4bf82a76b4b72c501f995a4f62e330219fe7aed1747a`。hostapd 2.12.1 `994bfae6b4277401eb34a605c8183505408ee85eda4d9648366a4300aa04931c`。Supplicantの採用配布物は未固定。 |
| FreeRADIUS | [公式FTP・.sig](https://www.freeradius.org/ftp/pub/freeradius/) または [公式署名付きタグ](https://github.com/FreeRADIUS/freeradius-server/releases) | 3.0.29公式tar.gz `0d7bc8fe9a6b0ffb8b91a53b77136c900231f707d615242c0ed336aa5b0615fb`。3.2.11 GitHubタグアーカイブ `505be573964cec270a9ae1b6d04f57581aa173f2dd48a2d24a8054e89bac3bdb`。4.0~alpha1公式tar.gz `321e3474bd1ed010943a30a39e06e863d28a6cf6495e2cda3511f09eed3c048f`。採用版は未決定。 |
| OpenSSL | OS配布修正版優先。専用版比較は [OpenSSL 3.5 LTS](https://openssl-library.org/source/) の署名付き公式配布 | 3.5.10は参照点。デプロイ版・ダイジェストは未固定。配布版のCVE修正番号を記録。 |
| Switch A | Ubuntu 24.04の署名付きカーネル6.8系候補、[Netfilter](https://www.netfilter.org/projects/nftables/) のnftables 1.0.9、libmnl 1.0.5、任意のlibnftnl 1.2.6を参照 | libnftnl 1.2.6 `ceeaea2cd92147da19f13a35a7f1a4bc2767ff897e838e4b479cf54b59c777f4`。カーネルABI・各パッケージハッシュ未固定。 |
| Switch B | [OVS公式](https://www.openvswitch.org/download/) 3.3.5参照、採用版は修正済みの同系列または配布版候補。Ubuntuゲストのin-tree `openvswitch` | バイナリ、モジュール、スキーマと署名・SHAは未固定。 |
| QEMUとOS | ホスト観測値QEMU 10.2.1。A/Bは [AlmaLinux 8](https://almalinux.org/get-almalinux/)、Switch／RADIUSは [Ubuntu 24.04／22.04](https://releases.ubuntu.com/) | 既存QEMUを使用候補として実パッケージ版を記録。ゲストISOは署名済みチェックサムと一致するイメージを選択し、ハッシュ未固定。 |

| ノード／ビルド | オプション・依存 |
|---|---|
| A/B | Cコンパイラ、make、pkgconf、`openssl-devel`（AlmaLinuxの修正版）。hostapは `CONFIG_DRIVER_WIRED=y`、`CONFIG_IEEE8021X_EAPOL=y`、`CONFIG_EAP_TLS=y`、`CONFIG_EAP_TLSV1_3=y`、`CONFIG_CTRL_IFACE=y`、`CONFIG_TLS=openssl`（2.11で確認、採用版の受理を再確認）。 |
| Switch A/B共通 | Ubuntuの `build-essential`、`pkg-config`、選択ビルドで `libssl-dev`。hostapdは有線ドライバ、Unix ctrl_iface、外部RADIUSクライアントを有効にする。 `driver=wired` の固定版を確認し、nl80211を使う構成だけlibnl依存を解決。自作側は対応版の `wpa_ctrl.c/h` とその必要なサポートコードを同じソースからビルド。 |
| Switch A | `CONFIG_BRIDGE`・`CONFIG_NF_TABLES`・`CONFIG_NF_TABLES_BRIDGE`、libmnl（`libmnl-dev`）、任意のlibnftnl。nft CLIは構築・診断用。 |
| Switch B | `CONFIG_OPENVSWITCH`、カーネルdata path `system`、DPDK・オフロードなし。make、C、Python、必要時libssl・libcap-ng。GitツリーはAutoconf・Automake・libtoolも必要。ovsdb-serverとovs-vswitchdを同一版でビルド。 |
| RADIUS | `build-essential`、`pkg-config`、`libssl-dev`、`libtalloc-dev`、正規表現系開発パッケージは3系の候補。専用prefixでEAP-TLS、OpenSSL、linelogを有効。4系の場合は固定版のconfigure結果とOCSPモジュール依存を別に確認し、3系設定・依存を流用前提にしない。 |

OSの動的リンクを基本とし、専用版が必要ならprefixとローダー・providerを揃える。ホストとゲストの標準OpenSSLを上書きしない。構築作業のログには採用ソース、configure結果、リンカ、利用バイナリの実版、実リンク先を保存する。 [固定版OVSビルド要件](https://github.com/openvswitch/ovs/blob/v3.3.5/Documentation/intro/install/general.rst) · [固定版FreeRADIUS configure.ac](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/configure.ac) · [STEP 03ビルド依存](level0_step03_authentication_oss.md)

## 3. 自作Makefile・設定

- `all`、`supplicant`、`switch`、`radius`、`test-unit`、`test-integration`、`clean`。C11、`-Wall -Wextra`、`-MMD -MP` 候補。出力 `build/<role>/`。Switch方式は `DP_NFT=1`／`DP_OVS=1` でビルドを選択し、未対応方式を設定したら失敗。Makefileは自動取得・インストールやホスト設定変更を行わない。 `clean` は自作出力に限定する。
- 自作設定はUTF-8の `key=value`、`#` から始まるコメント、キーの重複と未知キーを拒否。IDはASCII英数字・`_`・`-`（候補最大32文字）、IF名はLinux IF名規約、パスは用途別の絶対パス。設定は対象VMにのみ配置し、ソケットとログは所有者／専用グループで制限。秘密の値はサンプルに置かない。

| 設定先 | 値候補と根拠 |
|---|---|
| Supplicant A/B自作 | `node_id=A`／`B`、`access_if=access0`、`local_ip=198.18.10.11`／`.12`、`peer_ip` は相手、`probe_udp_port=40000`、`auth_wait_ms=30000`。制御パスは各ゲスト内 `/run/level0/wpa/access0`、OSS設定は専用ファイル。 |
| Switch自作 | `backend=nft`／`ovs`、`port_a=lan-a`、`port_b=lan-b`、`radius_if=radius0`、`poll_ms=250`、`fresh_ms=500`、`lease_ms=3000`、`revoke_target_ms=1000`、`session_cap_s=300`。nftは専用bridgeテーブル、OVSは専用bridge・ローカル制御ソケット。値と上限は詳細設計のレビュー候補。 |
| RADIUS自作 | `server_bin` は固定prefixの絶対パス、`raddb` は専用設定ルート、`result_log` は権限制限領域、`start_wait_ms=10000`、`stop_wait_ms=5000`。プロセス状態とログは別の判定。 |
| Supplicant OSS | `ap_scan=0`、`key_mgmt=IEEE8021X`、`eap=TLS`、`eapol_flags=0`、証明書と `domain_match="radius.level0.test"`。 `phase1` で1.0/1.1/1.2を無効、1.3を有効。厳格失効ケースは `ocsp=2` と直接署名リーフ。初回は完全ハンドシェイク。 |
| hostapd・RADIUS | hostapdは `driver=wired`、`ieee8021x=1`、`eap_server=0`、`auth_server_addr=198.18.20.2`、`auth_server_port=1812`、IFごとのctrl_iface。RADIUSは `198.18.20.2:1812`、NAS `198.18.20.1`、Message-Authenticator必須、対応版でTLS min/max 1.3、`TLS_AES_128_GCM_SHA256`・P-256・ECDSA/SHA-256、clientAuth、ローカルCRL、サーバーstaple、`Session-Timeout=300` 候補。リーフの証明書期限7日、CA90日候補。採用版ごとのパラメータ照合は受入ゲート。 |

[STEP 04ネットワーク・PKI設計](level0_step04_system_design.md) · [STEP 05時間候補](level0_step05_software_design.md) · [TLS 1.3具体設定](level0_step03_tls13_profile.md)

## 4. QEMU起動仕様

既存homelabのQEMUで4台を起動する候補。共通引数案は `-machine q35,accel=kvm -cpu host -display none -monitor none -nic none -rtc base=utc,clock=host`。各VMに固有の `-qmp unix:<dir>/<node>.qmp,server=on,wait=off` と `-serial unix:<dir>/<node>.serial,server=on,wait=off`、個別qcow2 overlayを `-drive file=<overlay>,if=virtio,format=qcow2` で接続。シリアルのゲスト起動引数・ログインを確認する。KVM起動失敗時はエラーを記録し、TCGに自動切替しない。

| VM | CPU・メモリ・論理ディスク | NIC候補（すべてvirtio-net-pci） |
|---|---|---|
| A | 1 / 1536 MiB / 20 GiB | `id=access-a`、`02:52:00:00:01:01`、`as.sock` クライアント |
| B | 1 / 1536 MiB / 20 GiB | `id=access-b`、`02:52:00:00:02:01`、`bs.sock` クライアント |
| Switch | 2 / 2048 MiB / 24 GiB | `lan-a`、`lan-b`、`radius` をサーバー側。MACは `02:52:00:00:01:02`、`02:52:00:00:02:02`、`02:52:00:00:03:01`。それぞれ `as.sock`、`bs.sock`、`sr.sock` |
| RADIUS | 1 / 2048 MiB / 24 GiB | `id=radius-r`、`02:52:00:00:03:02`、`sr.sock` クライアント |

L2は `-netdev stream,id=<netdev>,server=on|off,addr.type=unix,addr.path=<socket>`。クライアントのみ `reconnect-ms=1000` 候補。Switch側の各netdevに `-object filter-dump,id=<capture>,netdev=<netdev>,file=<pcap>,maxlen=4096`。ソケットの短いパス、所有権、同じラボ内のポート対応を照合する。試験プロファイルは管理NICなし、デフォルト経路なし。S–RをA/Bの転送面に入れない。TAP代替は専用セグメント、PAE宛先の転送確認、追加権限と撤去手順の承認後に評価。 [STEP 02のVM・NIC・QMP](level0_step02_network_design.md) · [QEMU 10.2.1マニュアルソース](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx)

## 5. 承認後のゲスト準備順

1. 採用OSS、署名・ハッシュ、取得経路と必要権限をレビューする。RFC 9190合格を主張する構成はサーバーstaplingの方式を選び、PoCの事前条件を満たす。
2. ホスト経路と候補IPの重複、ディスク・メモリ、KVM実行権限を確認。署名検証済みISO・依存物を取得し、読取り専用媒体からゲストへ搬入する。既存ホスト設定の変更は個別承認。サンドボックス外実行は必要な操作に限定。
3. ベースイメージへOS・開発依存を固定し、停止状態でA/B/S/Rのoverlayを用意。A/BのIDと鍵は複製後に個別設定。取得用NICを使用する別案は承認後にのみ実施し、試験起動には接続しない。
4. 各ゲストの専用prefixでビルドし、実バイナリ・カーネル機能・リンク先・設定構文を確認。試験鍵、CRL、stapleを権限制限領域に配置し、鮮度と時刻を確認する。システム標準のバイナリ・ライブラリは上書きしない。
5. A/Bのアクセス経路を隔離して初期化し、Switchの初期遮断、RADIUS専用経路、仮想シリアルを確認する。明示操作までEAP交換を防止できることを確認してから対象経路を開く。初期隔離はQMPのポート状態とゲストpcapで照合し、QMP応答のみで確定しない。順序・失敗時の閉鎖、復元は試験仕様CONFIG-01・NET-01で判定。採取時の権限、秘密管理と隔離はSTEP 02に従う。

未固定項目は採用版・署名検証、失効資料の配布と更新周期、4系／他OSSを試す場合の設定・監視差分、VMイメージのハッシュと経路重複。選定と構築着手はレビュー後とする。
