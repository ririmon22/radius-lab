# 使用OSSとビルド環境の依存関係

[Phase 0最終評価](../development/level0_step12_final_evaluation.md)の実測構成を基準とする。版は再現のための記録。後続Phaseの選択は[ロードマップ](../../ROADMAP.md)と[端末間保護の設計](../development/e2e_architecture.md)に従う。

## Phase 0の基準構成

| ノード | OS・使用OSS | ビルド時の依存 | 実行時の依存と用途 |
|---|---|---|---|
| 仮想化ホスト | QEMU 10.2.1、Linux KVM | 既存のQEMUを利用。配布物の照合に `gpgv`・`sha256sum`、VM資材に `qemu-img`・`cloud-localds` | KVMへのアクセス、4 VM分のqcow2とNoCloud媒体、3本の独立したUnix Socket、virtio NIC、QMP・仮想シリアル・filter-dump |
| 端末A／B | AlmaLinux 8.10、wpa_supplicant 2.12、専用OpenSSL 3.5.10 | Cコンパイラ、GNU make、pkgconf。wpa_supplicantは有線・802.1X・EAP-TLS・Unix制御IFを有効にし、専用OpenSSLのヘッダーとライブラリを指定 | wpa_supplicant、専用OpenSSL実体、有線アクセスIF、端末ごとの鍵・証明書・信頼設定。自作CアプリからUnix制御ソケットを利用 |
| Switch | Ubuntu 24.04、Linux 6.8.0-151-generic、hostapd 2.12.1、Linux Bridge、nftables 1.0.9-1ubuntu0.1、libmnl 1.0.5-2build1、libnftnl 1.2.6-2build1 | `build-essential`、`pkg-config`、`libmnl-dev`、`libnftnl-dev`。hostapdは有線・外部RADIUSクライアント・Unix制御IFの構成でビルド | Bridgeとnf_tablesのbridge family、Netlink、libmnl/libnftnl、hostapd、NASの共有秘密と独立したS–R経路。nft CLIは構築・診断に使用 |
| RADIUS | Ubuntu 22.04、FreeRADIUS 3.2.11＋リポジトリ内の限定改修、専用OpenSSL 3.5.10 | `build-essential`、`pkg-config`、`libtalloc-dev`、専用OpenSSLのヘッダー・ライブラリ。正規表現等の追加依存は固定ソースのconfigure結果とSTEP 07-Cの採用ビルド記録で確認。EAP-TLSとlinelogを有効化 | 専用prefixのradiusdとモジュール、対応するlibssl/libcrypto、raddb、端末信頼・失効情報、サーバー鍵・証明書、RADIUS共有秘密。OCSP stapleと保護成功順序は採用パッチを含めて評価 |

### 自作Cアプリ

ルートの [Makefile](../../Makefile) はGNU C11を使う。`HOSTAP_SRC` は固定したwpa_supplicant 2.12の展開先を指定し、同じツリーの `wpa_ctrl.c` と `os_unix.c` を使用する。Switchのビルドでは `pkg-config` で `libmnl` と `libnftnl` のコンパイル・リンク引数を取り、pthreadをリンクする。フルビルドの確認は `make all test`。OpenSSLへのリンクを照合する対象はEAP/TLSを実行するOSSバイナリと該当モジュール。

## 資格情報構成による追加依存

| 構成 | 用意するもの | 実行時に確認する依存 |
|---|---|---|
| OpenSSL生成の自己署名証明書を直接信頼 | OpenSSL CLIで作成した端末・サーバー別の鍵と証明書、相手証明書の信頼登録 | サプリカントとRADIUSの相互直接信頼への対応を事前確認。既存Phase 0のCRL・OCSP付き構成とは別プロファイルとして記録 |
| OpenSSLで作ったローカル試験CA | OpenSSL CLI、試験CA、別々のリーフ鍵・証明書、CRL、試験用OCSP応答 | 端末証明書検証用CRLとサーバー証明書用OCSP Stapling。試験CAの発行処理は認証サービスの外で実施 |
| 製造者発行IDevID | 対応実機、製造者の信頼情報、署名インターフェース、必要に応じてベンダーのドライバや暗号プロバイダ | 製品選定後に、対象OS・EAP実装からの鍵利用と失効方式を確認 |

[検証項目と資格情報の適用範囲](18_security_verification_items.md)

## 後続Phaseの依存

| Phase | 使用候補・前提 | 固定前に確認する点 |
|---|---|---|
| 1〜2 | hostap系のwpa_supplicant MKA、端末Linux Kernel MACsec、診断用のiproute2 | 採用するゲストkernelのMACsec対応、wpa_supplicantのMKAとLinux MACsecドライバのビルド設定・依存、同一IFでの有線EAPとの共存、SwitchでのMKAとMACsecの透過。固定版と設定はPhaseで確定 |
| 3〜5 | トンネル型EAPの実装候補、既存OpenSSL、模擬Evidence向けの試験署名鍵 | TLS 1.3・暗号結合・拡張メッセージを固定版ソースで確認。評価・共通CAK配送の実装依存は方式確定後に記録 |
| 6 | 商用スイッチと実機NIC | 型番・ファームウェアを固定し、同一ポートで802.1X、MKA透過、MACsec透過が共存することを確認 |

比較記録にはFreeRADIUS 4系、hostapd内蔵RADIUS、OVS 3.7.1がある。Phase 0の基準は上表のFreeRADIUS 3.2.11限定改修とLinux Bridge＋nftables。

## ビルドの再現に残す情報

- 配布物の版・署名・SHA-256、ゲストイメージの識別子、カーネルと開発用／実行用パッケージの実版、適用パッチのコミット。
- コンパイラの版、hostapのビルド設定、FreeRADIUSのconfigure結果、専用OpenSSLのprefixと実リンク先、`make all test`の結果。
- 固定版の取得と持込みは既存の署名照合・読取り専用ISOの手順を参照。秘密鍵と共有秘密は試験環境で管理する。

[ビルド仕様](../development/level0_build_specification.md) · [STEP 07-A／B 環境構築・配布物](../development/level0_step07_environment_build.md) · [STEP 07-C RADIUSビルド・採用パッチ](../development/level0_step07c_radius_feasibility.md)

## Phase 1再開時の依存確認

既存A/BのLinux 4.18.0-553.187.1.el8_10.x86_64で `CONFIG_MACSEC=m` とモジュール実体を確認した。現行wpa_supplicantは有線・EAP-TLS構成。MACsec用のlibnl開発メタデータをゲストの標準pkg-config検索範囲から取得できなかった。wpa_supplicant 2.12の固定ソースでは `CONFIG_DRIVER_MACSEC_LINUX` がlibnlとroute用リンクを要求する。追加するビルド候補はlibnl-3、libnl-genl-3、libnl-route-3と対応ヘッダー。[専用ゲスト用ビルド手順](../../scripts/phase1/build_supplicant.sh)に `CONFIG_MACSEC` と `CONFIG_DRIVER_MACSEC_LINUX` を追加した構成を記録した。libnlの採用版、署名、ハッシュ、リンク先は未確定。両端のビルドとMKA動作は未実施。

### Phase 1の実測更新

AlmaLinux 8 BaseOS署名済みメタデータで次のx86_64版を固定。RPMの署名とSHA-256を照合し、読取り専用ISOで搬入した。実行版は両ゲストに導入済みだったため、開発版だけを追加した。

| 配布物 | 版 | SHA-256 |
|---|---|---|
| libnl3 | 3.7.0-1.el8 | `a3b2aaeff620b83ca059cdb0c534b18182b8ecac80755799295191c8e7aa90f4` |
| libnl3-devel | 3.7.0-1.el8 | `0b694ca44d1f5fe7c2dceb45d9f43126122e73234d2c74eb15674f5a54349a3d` |

A/B共にwpa_supplicant 2.12のMKA対応版を別ディレクトリでビルドした。両バイナリのSHA-256は `785565d83df4c247fec83e8b16de820dbd96519efa77343fdd9d76b6a1a8696c`。実リンク先は `/lib64/libnl-{,genl-,route-}3.so.200` と専用OpenSSL prefix内の `libssl.so.3`、`libcrypto.so.3`。

### Phase 1／2の4VM構成

通常版は前節のwpa_supplicant 2.12とlibnl 3.7.0-1.el8を維持。Switchの保護モードにbridge `group_fwd_mask` と `meta broute` を使う。Noble 6.8.0-151-genericと既存nft 1.0.9-1ubuntu0.1で実測した。途中の更新試験だけAに [試験ビルド手順](../../scripts/phase1/build_test_rekey.sh) による別版を用い、局所のUnix制御口を通して上流KaYの更新要求を発行する。試験ビルドにPython 3と既存のCコンパイラ／GNU makeを使った。追加パッケージの導入はない。[4VMの証跡](../development/phase1_2_protected_trials.md)

統合保護モードは上記のNobleカーネルと既存libmnl/libnftnlを再利用し、アプリ内でbridge nftables brouteと既存sysfsのマスクを管理する。ビルドには `NFT_META_BRI_BROUTE` を含むLinux UAPIヘッダーが必要。専用Switchゲストでコンパイルと動作を確認した。[運用初期化](../development/phase2_operational_init.md) · [Phase 3固定候補比較](../development/phase3_teap_source_review.md)

Phase 3共通部はOpenSSLの `SSL_export_keying_material` とEVP_MAC、模擬EvidenceはEVP署名・検証と `RAND_bytes` を利用する。ホストの既存OpenSSL 3.5.5とRADIUSゲストの専用OpenSSL 3.5.10で、Cコンパイラ、pkg-config、Python 3を用いて[単体試験](../development/phase3_tls13_components.md)を実施した。ゲスト採用版のOpenSSL 3.5.10や既存OSS選定の変更はない。改修済みOSSへの統合とゲストの実リンク先の再照合は未実施。

Phase 3の限定改修はwpa_supplicant 2.12のWired、OpenSSL、EAP-TLS及びEAP-TEAP設定と、FreeRADIUS 3.2.11の実験モジュール `rlm_eap_teap` を別ビルドで使用する。FreeRADIUSのlibtalloc依存と既存のOCSP Stapling・保護成功パッチを引き継ぐ。固定アーカイブとビルド対象は[固定版への接続記録](../development/phase3_teap13_integration.md)に記載した。

修正版のPhase 3は既存の専用ゲストとOpenSSL 3.5.10で4VM実測した。Phase 4のレコード構文・署名検証は既存OpenSSL EVP APIを再利用し、新しいOSS依存は追加していない。[Phase 3実測](../development/phase3_teap13_integration.md) · [Phase 4実装状況](../development/phase4_evidence_exchange.md)

2026-12-05のPhase 3再試験は採用OSS・ビルドを変更せず、試験CAでOCSP応答とCRLを更新して実施した。Phase 4のTEAP用フレーミングと評価判定は既存のOpenSSL接続とEVPを使用し、新規依存はない。

Phase 4の隔離用EAP Type 255のフレーミングと評価判定は既存OpenSSLのAPIを再利用し、OSS版・依存は変えていない。専用OSSバイナリへの接続とゲストでの再ビルドは未実施。

Phase 4の登録選択は既存OpenSSLのTLS検証結果と `X509_digest()` を使用する。無鍵内側方式の導出は既存Exporterを利用し、新規ライブラリ依存はない。

Phase 4はwpa_supplicant 2.12、FreeRADIUS 3.2.11と専用OpenSSL 3.5.10を維持し、Phase 4用パッチを追加した。Phase 5共通部は既存OpenSSLの乱数と消去APIを利用する。新規ライブラリ依存はない。

Phase 5の配送共通部は既存OpenSSLに加え、Linux標準のファイル操作・`flock()`・`fsync()` を使用する。新規OSS依存なし。台帳は永続ローカルファイルを前提とする。

Phase 5の実TEAPループバックは既存のwpa_supplicant 2.12、FreeRADIUS 3.2.11と専用OpenSSL 3.5.10を使用した。採番ワーカーは既存Linux環境のpthreadとシステムコールを使う。新規OSS依存はない。

Phase 5のKaY接続は固定版wpa_supplicant 2.12の既存Linux MACsecドライバとゲスト導入済みlibnl3を再利用した。相手UIDとローカル鍵配送はLinuxの `SO_PEERCRED`、Unix SOCK_SEQPACKETを使用。新規OSS依存はない。

Phase 5の再確認共通部はC標準ライブラリのみを使用する。固定OSS版・ビルドオプションに変更はない。[実装とビルド記録](../development/phase5_periodic_recheck.md)
