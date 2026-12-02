# Level 0 STEP 03 — OSS選定・実現性調査

変更履歴（2026-12-02） — RFC 9190を基本プロファイルとする方針によりTLS 1.3を第一候補に変更。TLS 1.2はユーザー承認後の独立した互換性・切り分け試験に限定する。[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)

状態は比較レビュー案。構成Aと構成Bを同等の採用候補とする。バージョンは比較に使う固定点であり、出荷版・構築版の決定はレビュー後とする。「資料確認」は仕様または記載のソースで確認した事項、「実測待ち」は対象ゲスト・配布ビルドで未試験の事項を指す。ホスト・ゲストの設定変更、実装、ビルド、試験は未実施。

Level 0では802.1X・RADIUS・EAP-TLSで認証し、両端の有効な許可をSwitchが適用して初めて一般通信を通す。Switch VMの中だけを比較対象とし、STEP 02のA–Switch、B–Switch、Switch–RADIUSの分離を前提とする。OVSのカーネルデータパスはSwitchゲスト内部で使う。ホスト側のQEMUリンク方式とは独立した判断とする。MACsecとAttestationは将来の接続点のみ評価する。 [開発計画](level0_codex_plan.md) · [STEP 02設計案](level0_step02_network_design.md) · [システム要求仕様](../02_system_requirements/requirements.md)

## 1. ソフトウェア構成と固定版候補

| 要素 | 調査対象版・依存関係 | 責務と選定理由 |
|---|---|---|
| 共通のSwitchゲスト | Ubuntu Server 24.04、GAのLinux 6.8系列候補。ソース照合基準は上流 `v6.8`。UbuntuのABIリビジョン・パッチ・Kconfigは未確定 | 同一のゲスト・vCPU・RAMで双方を比較する。Aは `CONFIG_BRIDGE`・`CONFIG_NF_TABLES`・`CONFIG_NF_TABLES_BRIDGE`、Bは `CONFIG_OPENVSWITCH` と必要なvport・機能を実機で確認する。 [Linux v6.8 bridge](https://github.com/torvalds/linux/tree/v6.8/net/bridge) · [netfilter Kconfig](https://github.com/torvalds/linux/blob/v6.8/net/bridge/netfilter/Kconfig) · [OVS Kconfig](https://github.com/torvalds/linux/blob/v6.8/net/openvswitch/Kconfig) |
| hostapd・wpa_supplicant | 共通候補はhostap 2.11。同一系列で有線ドライバを比較する。Cコンパイラ・make、`CONFIG_DRIVER_WIRED=y`、Unix制御インターフェース、Linux packet socket。SupplicantではEAP-TLSとTLSバックエンドを有効化する。SwitchのEAP中継ビルドとSupplicantのTLS依存は個別に確認する | hostapdはアクセスごとのAuthenticator・RADIUSクライアント。Supplicant A/Bは共通のアプリとwpa_ctrlを使い、端末ごとの設定で認証する。2.11のソース参照に第三者の固定タグを使用した。上流配布物との照合・ビルドフラグの実効値は未確認。 [hostap公式](https://w1.fi/) · [2.11参照ソース](https://github.com/Yamatohimemiya/hostapd/tree/v2.11) |
| FreeRADIUS・OpenSSL | FreeRADIUS 3.2.7、OpenSSLは各ゲストの配布版を優先。FreeRADIUSの開発ヘッダ、ツールチェーン、`rlm_eap`・`rlm_eap_tls` の実ビルドとリンク先を確認する。OpenSSLの版・TLSの共通条件はゲストごとに未確定 | S–R専用経路のEAPサーバー。試験用証明書の検証と認可結果をRADIUSで返す。TLS 1.3（RFC 9190）を第一候補とし、3.2.7は比較時のソース参照点とする。構築候補の条件と3.2.11で残るstaplingの検証は[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)を参照。 [FreeRADIUS 3.2.7 EAP設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_7/raddb/mods-available/eap) · [EAP-TLS実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_7/src/modules/rlm_eap/types/rlm_eap_tls/rlm_eap_tls.c) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) |
| Aの転送・制御 | Linux Bridgeとカーネルnf_tablesは上記カーネル。nftables 1.0.9はユーティリティ候補。Controllerはlibmnl 1.0.5を用いた公開netlink UAPIを基準とし、libnftnl 1.2.6によるメッセージ組立も比較する | BridgeがMAC学習と転送候補を決定し、nftablesの `bridge` ファミリーが通過を判定する。構築・診断ユーティリティは通常時のControllerに不要。libnftnlの固定版ヘッダ・パッケージ組合せは追加照合が必要。 [Bridge filtering](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering) · [nftables netlink仕様](https://docs.kernel.org/netlink/specs/nftables.html) · [libnftnl公式](https://www.netfilter.org/projects/libnftnl/) |
| BのOVSユーザー空間 | Open vSwitch 3.3.5の同一ビルドで `ovs-vswitchd` と `ovsdb-server` を使用。Cコンパイラ・GNU make・Python 3.6以上。GitツリーのビルドはAutoconf・Automake・libtoolも必要。OpenSSL、libcap-ng、Unboundは用途に応じた依存。Level 0はゲスト内Unixソケット、DPDK・ハードウェアオフロードなし | ovsdb-serverはOVSDBを提供し構成を保持。ovs-vswitchdは構成を適用し、OpenFlowパイプラインの処理・カーネルフロー管理を行う。OSの配布版を使う場合は上流との差分も照合する。 [OVSリリース一覧](https://www.openvswitch.org/download/) · [OVS 3.3.5ビルド要件](https://github.com/openvswitch/ovs/blob/v3.3.5/Documentation/intro/install/general.rst) |
| BのOVSDB・OpenFlow | OVSDBはRFC 7047のJSON-RPCと `Open_vSwitch` スキーマ8.5.1。OpenFlowは1.3（仕様1.3.5、wire version 0x04）を比較基準。1.4 bundleは原子更新が必要な場合の追加候補 | OVSDBでBridge、Port、Interface、Controllerの構成と実状態を読み書きする。OpenFlowで転送ルールと統計を操作する。 [RFC 7047](https://www.rfc-editor.org/rfc/rfc7047.html) · [3.3.5のスキーマ](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.ovsschema) · [ONF OpenFlow 1.3.5](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf) |
| BのOVS Kernel Datapath | ゲストカーネル付属の `openvswitch` モジュール、`datapath_type=system`。カーネルUAPIはGeneric Netlink。ユーザー空間とカーネルの版は独立して記録 | vportから受けたフレームをカーネルフローに照合し、ヒットはアクション実行、ミスはovs-vswitchd側へupcall。OpenFlowルールは論理ポリシーで、カーネルフローはその実行に使う。Controllerの直接操作対象はOpenFlow・OVSDBとする。 [カーネルDatapath資料](https://docs.kernel.org/networking/openvswitch.html) · [OVS dpif-netlink](https://github.com/openvswitch/ovs/blob/v3.3.5/lib/dpif-netlink.c) |

ゲスト内の権限候補は、hostapdのpacket socketにCAP_NET_RAW、転送設定を担当するプロセスに必要なCAP_NET_ADMINまたは対象制御ソケットへのアクセス。稼働時の最小権限、ソケットの所有権、起動時に権限を落とせる構成は比較試験で確認する。

取得候補は公式リリースとゲストの署名付きパッケージリポジトリ。構築前に取得元・署名・SHA-256・配布パッチ・ビルドオプションを台帳に固定する。配布アーカイブの署名とハッシュは未検証。以下のGit blob IDは読んだファイルの照合情報として扱う。 [Netfilter配布元](https://www.netfilter.org/projects/nftables/) · [FreeRADIUSリリース](https://www.freeradius.org/releases/) · [OpenSSL配布元](https://openssl-library.org/source/)

## 2. ソース・関数・接続境界

| 範囲 | 確認した関数・引数・戻り値と役割 |
|---|---|
| 共通 / 公開C API | `src/common/wpa_ctrl.h` の `struct wpa_ctrl *wpa_ctrl_open(const char *ctrl_path)` は接続ハンドルまたはNULL。`int wpa_ctrl_attach(struct wpa_ctrl *ctrl)` は成功0、失敗−1、タイムアウト−2。`int wpa_ctrl_request(struct wpa_ctrl *ctrl, const char *cmd, size_t cmd_len, char *reply, size_t *reply_len, void (*msg_cb)(char *, size_t))` は同じ戻り値で、応答の `FAIL` も判定する。`int wpa_ctrl_recv(struct wpa_ctrl *ctrl, char *reply, size_t *reply_len)` は0/−1。長さは入出力。イベント側は `wpa_ctrl_get_fd(ctrl)` のfdをpollする。 [公式API資料](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) · [2.11参照ヘッダ](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/src/common/wpa_ctrl.h) |
| 共通 / hostapd内部 | `driver_wired.c` の `handle_read(int sock, void *eloop_ctx, void *sock_ctx)` はvoid。EtherType PAE用のpacket socketを使用。`wired_send_eapol(void *priv, const u8 *addr, const u8 *data, size_t data_len, int encrypt, const u8 *own_addr, u32 flags, int link_id)` はintで、送信結果を返す。`ieee802_1x_set_sta_authorized(struct hostapd_data *hapd, struct sta_info *sta, int authorized)` はvoid。認可フラグ更新とイベント発行経路を確認。イベントは転送データパス適用の証明から独立して扱う。 [有線ドライバ](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/src/drivers/driver_wired.c) · [802.1X](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/src/ap/ieee802_1x.c) · [STAイベント](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/src/ap/sta_info.c) |
| A / 公開C APIとUAPI | `mnl_socket_open(int bus)` は `struct mnl_socket *` またはNULL。`mnl_socket_sendto(const struct mnl_socket *nl, const void *req, size_t len)` は `ssize_t` で送信バイト数または−1。`int mnl_cb_run(const void *buf, size_t numbytes, unsigned int seq, unsigned int portid, mnl_cb_t cb_data, void *data)` はエラー・停止・継続の値を伝播する。NLM_F_ACKの結果とルール・集合のダンプを照合する。 [libmnl 1.0.5 socket](https://www.netfilter.org/projects/libmnl/doxygen/html/group__socket.html) · [callback](https://www.netfilter.org/projects/libmnl/doxygen/html/group__callback.html) |
| A / カーネル内部 | `br_handle_frame_finish(struct net *net, struct sock *sk, struct sk_buff *skb)` はintの受信・転送処理ハンドラ。通常の処理出口は0。`nf_tables_commit(struct net *net, struct sk_buff *skb)` はintでコミットの成功0または負のエラー。集合操作は `nf_tables_newsetelem(struct sk_buff *skb, const struct nfnl_info *info, const struct nlattr * const nla[])`、intで成功0またはエラー。Controllerの境界は `NETLINK_NETFILTER` のバッチ、集合、ルール取得操作。ポート監視はrtnetlink。 [v6.8 br_input.c](https://github.com/torvalds/linux/blob/v6.8/net/bridge/br_input.c) · [v6.8 nf_tables_api.c](https://github.com/torvalds/linux/blob/v6.8/net/netfilter/nf_tables_api.c) |
| B / OVSDB | 公開プロトコルは `get_schema`、`transact([db, operations…])`、`monitor([db, monitor-id, requests])` 等。JSON-RPC IDを照合し、`transact` では各操作の結果・errorを確認する。OVS内部の `enum ovsdb_idl_txn_status ovsdb_idl_txn_commit(struct ovsdb_idl_txn *txn)` は `TXN_INCOMPLETE`、`TXN_SUCCESS`、`TXN_UNCHANGED`、`TXN_TRY_AGAIN` 等。Controllerは公開プロトコルを境界とし、組込みIDLは固定版での代替評価に限る。 [RFC 7047](https://www.rfc-editor.org/rfc/rfc7047.html) · [ovsdb-server.c](https://github.com/openvswitch/ovs/blob/v3.3.5/ovsdb/ovsdb-server.c) · [ovsdb-idl.h](https://github.com/openvswitch/ovs/blob/v3.3.5/lib/ovsdb-idl.h) · [Bridge構成適用](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/bridge.c) |
| B / OpenFlow・Datapath | ソケットでHello、Features、FlowMod、Error、Barrier、Multipart Statsを使用。FlowModには個別の成功応答がなく、XID付きError、Barrier、実ルールと通信結果で確認する。固定版 `lib/vconn.c` の `int vconn_open(const char *name, uint32_t allowed_versions, uint8_t dscp, struct vconn **vconnp)`、`int vconn_send(struct vconn *, struct ofpbuf *)`、`int vconn_recv(struct vconn *, struct ofpbuf **)` は0またはエラー値。採用時は公開wire仕様を優先し、vconn案は依存とABIを別評価する。内部 `handle_flow_mod(struct ofconn *ofconn, const struct ofp_header *oh)` は `enum ofperr` で成功0またはOpenFlowエラー。内部の `int dpif_netlink_open(const struct dpif_class *class, const char *name, bool create, struct dpif **dpifp)` は0またはエラー値で、`void dpif_netlink_operate(struct dpif *dpif_, struct dpif_op **ops, size_t n_ops, enum dpif_offload_type offload_type)` は個別操作の結果を各要素に返す。カーネルの `void ovs_dp_process_packet(struct sk_buff *skb, struct sw_flow_key *key)` は転送・upcallを行う。 [vconn実装](https://github.com/openvswitch/ovs/blob/v3.3.5/lib/vconn.c) · [OpenFlow処理](https://github.com/openvswitch/ovs/blob/v3.3.5/ofproto/ofproto.c) · [v6.8 Datapath](https://github.com/torvalds/linux/blob/v6.8/net/openvswitch/datapath.c) |

参照時のGit blob IDは、OVS `ofproto/ofproto.c` が `122a06f3032f516d7fa6dca43e4f56aef6bdc65f`、`vswitchd/vswitch.xml` が `882add5b5e4c21eb52e1f4b048e73a8329650059`、Linux `net/openvswitch/datapath.c` が `11c69415c60529ee8b0b35f5c60fef694d2bcfae`。hostap参照タグの `driver_wired.c` は `03366b8e4b07700f092aab7bc0542c4945e5e4c8`。libnftnl 1.2.6の固定版関数照合は未完了のため、構成Aの比較基準は上記のUAPIとlibmnlに置く。

## 3. 14の比較観点

| 観点 | A · hostapd＋Linux Bridge＋nftables | B · hostapd＋OVS＋OpenFlow |
|---|---|---|
| 1. 構成・責務 | hostapdが認証、BridgeがL2転送、nf_tablesが許可を強制。 | hostapdが認証、ovsdb-serverが構成保持、ovs-vswitchdがOpenFlow処理、カーネルデータパスがフレーム転送。 |
| 2. 版・依存 | ゲストカーネルのbridge/nf_tablesとlibmnlを基準。libnftnlは任意の追加依存。 | OVS 3.3.5とゲストのin-treeモジュール、JSON-RPCとOpenFlow接続が必要。 |
| 3. 主要関数 | bridge入力、nf_tablesバッチ、libmnlの仕様を2節に記載。 | IDL、vconn、ofproto、dpif-netlink、カーネル入口を2節に記載。 |
| 4. Cアプリ連携 | wpa_ctrl＋rtnetlink＋netfilter netlink。同一イベントループでポート状態と制御結果を照合。 | wpa_ctrl＋OVSDB＋OpenFlow。実際の `Interface.ofport` とOpenFlowのポート記述を照合し、ポート再生成時の番号再利用を扱う。 |
| 5. CLIを介さない制御 | 集合の追加・削除をバッチで適用し、ACKとreadbackを確認する。 | OVSDBトランザクションとOpenFlow FlowMod。OVSDB書き込み成功後もovs-vswitchdの適用とOpenFlowの実状態を確認する。 |
| 6. 認証結果連携 | アクセスNICごとのhostapd ctrl_ifaceを監視。イベントとSTA実状態を照合して許可を更新。 | アクセスと1対1に対応するhostapdの受信IF・ctrl_ifaceを設け、同じ状態管理を使う。 |
| 7. 未認証遮断 | `bridge forward` 既定drop。送信元・宛先ポート双方の期限付き許可がある場合のみ通す。Bridgeのinput/outputや別経路も試験する。 | 明示的なtable-miss dropと方向別出力。承認されたA/Bポート対に限り許可し、`NORMAL`・`FLOOD`・`ALL` による転送を使わない。制御接続はゲスト内Unixソケット。in-band制御フローによる迂回を避けるためout-of-band設定やhidden flowの実態を確認する。 |
| 8. EAPOL | アクセスNICで有線hostapdにローカル配送。PAE宛先とユニキャスト応答を観測する。Bridgeのポート間EAPOL転送は拒否。 | アクセスごとのOVS internal portにhostapdを接続する案。各対の `in_port` と `eth_type=0x888e` のフローで、アクセスNICと対応internal portの間だけを双方向に接続する。一般通信ルールより優先し、対応する制御経路以外のEAPOLをdropする。内部ポートからの一般通信もdropし、EAPOLが他方やRADIUS側へ出ないことを確認。 |
| 9. broadcast・multicast | 学習済みユニキャスト以外も、Bridgeが選ぶ各送出ポートに共通の許可条件を適用する。ARP、IPv6 ND、未知ユニキャストを対向で観測。 | A/Bが双方許可された場合のみ、明示した相手アクセスポートに出す。2ポート構成では複製グループを要しない。VLANタグ付きフレームを含め採用する対象範囲を固定し、EAPOLや管理経路との迂回を確認する。 |
| 10. MKA・MACsec | 将来は親NICでEAPOL/MKAを終端し、復号側MACsec論理IFのみをBridgeに加入させる候補。 | 将来は親NICでEAPOL/MKAを終端し、Linux MACsec論理IFを `type=system` のOVSポートに追加する候補。対象ゲストで加入可否、MTU、暗号化・復号後のパスを要実測。 |
| 11. Attestationに基づく認可 | 将来、検証結果を端末・ポート・認証世代に紐づけて期限付き集合を更新する候補。 | 同じ判定をOpenFlowフローに反映。cookieで世代を追い、必要時はbundleを評価。MACsec SAの維持と切替時の通信を実測する。 |
| 12. 制御プロセス異常 | Controllerやhostapd停止後も既存ルールが残り得る。期限付き集合と既定dropを使い、異常時の失効時間を測る。 | `fail_mode=secure` は自律的な学習スイッチへの切替を防ぐ設定。既存フローの即時失効には期限・削除が必要。ovs-vswitchd停止時はカーネルキャッシュ残存も別途試験する。 |
| 13. エビデンス | ACK、ルール・集合・カウンタのnetlink取得。QEMU pcap、hostapd/RADIUSログと送受信記録を照合。 | OVSDBの設定・ポート、OpenFlowのcookie付きルール/ポート統計、必要時に診断目的のカーネルフロー統計。QEMU pcapとログを同条件で照合。 |
| 14. 工数・性能・拡張性 | 構成要素と外部プロトコルの数が少なく、2ポート共通許可の実装規模を抑えやすい見込み。将来の多段ポリシーはルールの構成・運用を別途設計する。 | OVSDBとOpenFlowの接続・再同期、EAPOL用内部ポートの追加で初期工数が増える見込み。多段テーブル、マッチ、統計へ拡張しやすい。実効性能はカーネルモジュール、upcall・キャッシュ、ルール更新に依存。 |

資料上、Bridgeの `forward` は他ポートへの転送経路であり、ローカルinput/outputとは別。OVSの内部ポートやsecure、in-band制御は固定版スキーマ付属資料に記載がある。EAPOLの実着信、OVS内部ポートへの明示配送、OVSデータパス残留の時間、性能は実測待ち。 [Bridge hooks](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering) · [OVS 3.3.5スキーマ解説](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.xml) · [Linux MACsec実装](https://github.com/torvalds/linux/blob/v6.8/drivers/net/macsec.c) · [Attestation設計検討](../design_studies/attestation_timing.md) · [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html)

## 4. Controllerの共通化

- 共通層は論理ポートID、端末ID・MAC、認証世代、認可期限、希望状態と適用済み状態を持つ。hostapdのイベント受信口と `STA <MAC>` 照会口は分ける。`AP-STA-CONNECTED`・`AP-STA-DISCONNECTED` は状態再確認の契機とし、照会でAUTHORIZED状態とポート対応を確認する。イベント欠落、ctrl_iface切断、リンク断、ifindex/ofport再割当、hostapd再起動で許可を失効させ、新しい認証を要求する。端末の識別とMACアドレスは別に扱う。 [hostapd制御コマンド](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/hostapd/ctrl_iface.c) · [STA状態の応答処理](https://github.com/Yamatohimemiya/hostapd/blob/v2.11/src/ap/ctrl_iface_ap.c)
- 共通の操作契約案は `resolve_ports`（論理ID→現ポートと世代）、`apply_policy`（希望状態・世代・期限を反映）、`read_policy`（実ルールと適用状態）、`read_counters`（観測点別統計）、`invalidate`（対象セッションの遮断）。共通結果は適用済み、遮断済み、再試行、失敗、状態不明。ACKだけで適用済みにせず、切断・タイムアウト・読戻し不一致を明示する。
- Aのアダプターはifindex、nf_tablesセット、バッチとACKを扱う。BはOVSDB行UUIDとofport、OpenFlow XID・cookie・Barrier・統計、必要時bundleを扱う。AのバッチとBのBarrierは同じ原子性を持たない。Bの通常更新は閉じる側を先に適用し、削除・読戻し後に新しい許可を開く順序を評価する。複数世代の統計値を混ぜない。
- 異常時は受信済みの許可を更新し続ける条件を制限する。Aはカーネル側の要素期限、Bは生きているovs-vswitchd上のフローhard timeoutを候補とする。両方式で更新が期限を実際に延長するかを試験する。Bのdatapath残留や復旧前に許可が閉じる時間が要求を満たさない場合は、対象NICを閉じる独立した監視手段を比較する。期限内の既存認可の扱いはRADIUS停止（ABN-05・06）とController障害（L0-T10）を分けて決める。 [nftables netlink仕様](https://docs.kernel.org/netlink/specs/nftables.html) · [OpenFlow 1.3.5仕様](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf)

## 5. 比較試験と残る判断

| 試験 | 共通の方法と確認条件 |
|---|---|
| SW-01 ビルドと依存 | 公式配布物の署名・ハッシュ、ゲストでの実ビルドとライブラリ解決、カーネルオプション、バイナリ版、ソケット権限を確認。OVSで `system` datapathが実際に選ばれたことを確認。hostapの比較参照ソースを上流配布物と照合。 |
| SW-02 EAPOL・状態連携 | 両方式でPAE宛先、ユニキャスト、両方向EAPOLを各リンクpcapとhostapdのログ、RADIUSログで照合。STA状態と成功・失敗イベントを突き合わせ、特にBのinternal portのpacket socket配送を判定する。 |
| SW-03 一般通信の強制 | 両端未認証、片端のみ、両端許可、正規証明書へのポリシー拒否、再接続を比較。知られた宛先、未知ユニキャスト、broadcast、multicast、ARP・IPv6 NDを両方向に送り、実ルール・カウンタ・対向pcapで評価。 |
| SW-04 異常と復旧 | Controller停止・再起動、hostapd停止、リンク断・ifindex/ofport再生成、制御応答消失を個別に試験。Bはovsdb-server停止とovs-vswitchd停止も分離し、キャッシュしたフローがある状態で測る。期限までの通過件数、最後の受信から失効までの観測、再認証前の漏えい、状態再同期を記録。 |
| SW-05 工数・性能 | 同じVMと生成トラフィックでCPU、メモリ、初回と定常の遅延、スループット、認可更新から転送変化までの時間を比較。複数回実施し、pcap有無、負荷、試行回数、失敗件数も記録。工数は依存・API別の作業と試験実績で比較。 |
| SW-06 将来機能 | 別途承認後にMACsec論理IF加入、親IFの一般転送遮断、ポリシー更新前後のSA・転送状態を確認。Attestation結果のセッション結合と失効は設計検討対象。 |

SW-01は構築候補の版と配布元を確定後、STEP 07で実測する。SW-02はSTEP 07・08、SW-03・04はSTEP 09・11、SW-05は試験条件をSTEP 06で定義しSTEP 09以降に評価する。SW-06は将来レベルで扱う。L0-T04〜07・10・11およびCON-05が比較時の主な判定根拠。転送開始・遮断遅延の許容値（OPEN-04・06）、OVSのOpenFlow 1.4採否、OVS内部ポート案の成立条件、固定パッケージ・ハッシュ、障害時に独立監視が必要かは未確定。採用方式はレビューと比較試験の結果を受けて決定する。

Level 3のレビュー質問候補は、OVSDBの設定成功とデータパス適用を別に確認する理由と、Controller停止後の残存許可を両構成でどう立証するか。回答・評価・補足はレビュー後に記録する。
