# Level 0 STEP 04 — システム基本設計

変更履歴（2026-12-02） — RFC 9190を基本プロファイルとする方針によりTLS 1.3を第一候補に変更。TLS 1.2はユーザー承認後の独立した互換性・切り分け試験に限定する。[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)

状態：レビュー案。STEP 03で承認されたOSS比較を設計の入力とする。環境構築、設定適用、本実装、試験は未実施。本文中の設定値と制御方法は候補。

## 1. システム概要と目的

A・BがそれぞれEAP-TLSでRADIUSサーバーと相互認証し、サーバーの接続ポリシーで許可され、Switchが両端の現在の認可を実データパスに適用したときに、A・B間の試験通信が双方向で成立することを確認する。認証失敗、ポリシー拒否、判定不能、転送適用失敗を別に診断する。Linux Switch VMの候補は **構成A（hostapd＋Linux Bridge＋nftables）** と **構成B（hostapd＋OVS＋OpenFlow）**。実装順は比較と設計レビュー後に決める。

Level 0の試験データは平文の合成データ。結果はSYS-001・002の身元確認・認可・転送制御の部分検証として扱う。両リンクのMACsec保護を含む合否は将来レベルの検証で判断する。資格情報は試験用X.509を使用し、IEEE 802.1AR完全準拠の判定は将来の機器ID設計に持ち越す。 [システム要求仕様](../02_system_requirements/requirements.md) · [開発計画](level0_codex_plan.md) · [STEP 03の比較調査](level0_step03_oss_selection.md)

## 2. システム構成図 · CON-02・05、FUNC-02〜04

```mermaid
flowchart LR
    subgraph Host["homelab · QEMU/KVM · CON-01/02"]
        A["Supplicant A"]
        B["Supplicant B"]
        S["Linux Switch VM<br/>構成A または 構成B · FUNC-04"]
        R["FreeRADIUS VM<br/>FUNC-02/03"]
        M["ホストからの仮想シリアル操作 · CON-05"]
        A ---|"A–S 独立L2 · EAPOL / 試験通信"| S
        B ---|"B–S 独立L2 · EAPOL / 試験通信"| S
        S ---|"S–R 専用L2 · RADIUS"| R
        M -.-> A
        M -.-> B
        M -.-> S
        M -.-> R
    end
```

## 3. ハードウェア・VM構成

| ノード | STEP 02に基づく候補 | 配置上の理由 |
|---|---|---|
| homelab | x86-64、Intel VT-x、QEMU 10.2.1、KVM | 4台の独立VMで役割・時刻・ネットワークを明示して観測する。KVM APIは確認済み。起動と4台同時負荷は未測定。 |
| A／B | AlmaLinux 8系、各1 vCPU、1536 MiB、20 GiB、アクセスNIC各1 | OS・ソース・バイナリを揃え、設定・識別子・鍵を別にする。 |
| Switch | Ubuntu 24.04、2 vCPU、2048 MiB、24 GiB、NIC 3 | A/Bを独立ポートとして扱い、RADIUSを別経路に置く。A/B方式の比較は同じ資源で行う。 |
| RADIUS | Ubuntu 22.04、1 vCPU、2048 MiB、24 GiB、NIC 1 | 認証・認可とL2転送を分離し、RADIUS停止を独立して観測する。 |

第一候補はUnixソケットのQEMU streamバックエンド。TAP＋専用ホストブリッジはL2搬送方式の代替候補で、Switch VM内のA/B方式とは別の選択。virtio-net、VM別qcow2 overlay、仮想シリアル、KVM試験時の権限はSTEP 02の確認計画に従う。 [STEP 01](level0_step01_homelab.md) · [STEP 02](level0_step02_network_design.md) · [QEMU 10.2.1起動オプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx)

## 4. ネットワーク構成

| 経路 | NICとアドレス候補 | 通過条件 |
|---|---|---|
| A–S、B–S | A `access0 198.18.10.11/24`、B `access0 198.18.10.12/24`、Switch `lan-a`・`lan-b` はIPなし | 2本の独立L2。EAPOLはポートごとにローカル終端。一般通信は両端の許可が適用された場合だけ転送する。 |
| S–R | Switch `radius0 198.18.20.1/30`、RADIUS `radius0 198.18.20.2/30` | UDP/1812候補。アクセス用Bridge／OVSに収容せず、ルーティングしない。 |
| 管理・取得 | 4台にVM別の仮想シリアル。取得物は承認済みの取得経路と読取り専用媒体 | 試験プロファイルは管理NIC、NAT、デフォルト経路を持たない。ホストVPN等とのIP重複は構築前に確認する。 |

初期データパスは既定拒否。ARP、IPv6 ND、broadcast、multicast、未知ユニキャストも両ポートの許可を要する。制御例外はEAPOLに限定する案とし、タグ付きフレームやSwitch自身のローカル配送も試験対象にする。試験アプリの第一候補は、連番・試行IDを持つUDPの双方向送受信。遮断試験では端末アプリの送信制限と独立した試験送信を用い、送信側のpcapで実際にフレームが出たことを確認する。 [STEP 02のNIC・隔離設計](level0_step02_network_design.md) · [Linux Bridge hooks](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering) · [OpenFlow 1.3.5](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf)

## 5. 適用規格と責務

| 規格・仕様 | 適用範囲 |
|---|---|
| IEEE 802.1X、RFC 3748 | ポートアクセス制御、EAPOLによるSupplicant–Authenticator間の運搬、EAPの方式選択と結果。 [IEEE 802.1X](https://1.ieee802.org/security/802-1x/) · [RFC 3748](https://www.rfc-editor.org/rfc/rfc3748.html) |
| RFC 2865、3579、3580 | NASとRADIUS間の要求・応答、EAP-MessageとMessage-Authenticator、802.1XのRADIUS属性の指針。 [RFC 2865](https://www.rfc-editor.org/rfc/rfc2865.html) · [RFC 3579](https://www.rfc-editor.org/rfc/rfc3579.html) · [RFC 3580](https://www.rfc-editor.org/rfc/rfc3580.html) |
| RFC 5216、9190、5280 | EAP-TLS、TLS 1.3利用時の要件、X.509の証明書・認証パス・失効。TLS 1.3／RFC 9190を第一候補、TLS 1.2／RFC 5216を承認が必要な切り分け用候補とする。 [RFC 5216](https://www.rfc-editor.org/rfc/rfc5216.html) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) · [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) |
| RFC 7047、ONF OpenFlow 1.3.5 | 構成Bでの構成管理と転送ルール操作。1.4 bundleは条件付きの比較項目。 [RFC 7047](https://www.rfc-editor.org/rfc/rfc7047.html) · [ONF仕様](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf) |
| IEEE 802.1AR、802.1X MKA、802.1AE、RFC 9334 | 将来レベルで機器ID、鍵合意、リンク保護、Attestationを扱う。Level 0の責務境界は18節に記載。 [802.1AR](https://1.ieee802.org/security/802-1ar/) · [802.1AE](https://1.ieee802.org/security/802-1ae/) · [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html) |

## 6. 機能配置図 · FUNC-01〜04・06・07

```mermaid
flowchart LR
    subgraph Ends["A/B 各端末 · FUNC-02/06"]
        App["共通Cアプリ<br/>メニュー・状態表示・試験Socket"]
        WPA["wpa_supplicant<br/>EAP-TLSとサーバー検証"]
        App <-->|wpa_ctrl| WPA
    end
    subgraph SW["Switch · FUNC-04/06"]
        H["hostapd<br/>ポート別EAP中継"]
        C["C Controller<br/>認可状態・適用・監視"]
        D["方式別データパス<br/>nftables または OVS/OpenFlow"]
        H -->|ctrl_iface| C
        C <-->|設定と読戻し| D
    end
    subgraph AAA["RADIUS · FUNC-02/03/07"]
        R["FreeRADIUS<br/>証明書検証・接続判定"]
        P["C監視アプリ候補<br/>プロセスと結果ログ"]
        R -->|構造化記録| P
    end
    K["試験PKI・登録台帳 · FUNC-01"] --> WPA
    K --> R
    WPA <-->|EAPOL| H
    H <-->|RADIUS| R
```

## 7. OSSと自作機能の責務分離

| 領域 | OSSの役割 | Cアプリの役割 |
|---|---|---|
| 端末 | wpa_supplicantとOpenSSLがEAP-TLS・証明書検証 | メニュー、制御要求、結果監視、合成データの送受信。A/Bは同一ソースと別設定。 |
| Switch共通 | hostapdがEAPOLを終端し、RADIUSの要求・応答を中継 | ポートと認証世代を対応づけ、現状態照会、許可の適用・解除・読戻し、タイムアウト、ログを扱う。 |
| 構成A | Linux Bridgeとカーネルnf_tablesが転送・遮断 | rtnetlinkでポートを監視。Netfilter Netlinkで期限付き許可をバッチ更新し、ACKと実ルールを確認。 |
| 構成B | ovsdb-serverが構成保持、ovs-vswitchdがOpenFlow処理・カーネルフロー管理、system datapathがフレーム処理 | OVSDBで構成を確認し、OpenFlowで方向別ルールを適用・照会。ovs-vswitchdの管理するカーネルフローとは制御境界を分ける。 |
| RADIUS | FreeRADIUSとOpenSSLが証明書検証・ポリシー・応答生成 | 監視アプリ候補が起動、終了、専用結果ログの収集を行う。 |

Switch Controllerの共通契約はポート解決、希望状態の適用、実状態・統計読取り、無効化。AのNetlinkバッチとBのBarrierは同じ原子性ではない。Bは既定drop、明示出力、`fail_mode=secure`、out-of-band制御を候補とし、EAPOLは各アクセスと対になるinternal portだけに中継する。Aは `bridge forward` の既定dropを候補とし、hostapdはアクセスNICでEAPOLをローカル受信。両方式とも入出力の迂回とカーネル転送の実態をPoCで確認する。通常制御は公開IPCを用い、構築・診断でCLIを使える。 [STEP 03比較](level0_step03_oss_selection.md) · [Linux v6.8 bridge受信処理](https://github.com/torvalds/linux/blob/v6.8/net/bridge/br_input.c) · [nftables Netlink仕様](https://docs.kernel.org/netlink/specs/nftables.html) · [OVS 3.3.5設定スキーマ](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.xml)

## 8. 通信インターフェース

| ID | 端点と経路 | 情報・判定 |
|---|---|---|
| IF-01 | A/B ↔ hostapd、アクセスL2 | EAPOL `0x888e`。開始・交換・終了をポート別に観測。 |
| IF-02 | hostapd ↔ FreeRADIUS、専用UDP/1812 | EAP-Message、State、Message-Authenticator等。応答検証はhostapd側の責務。共有秘密はこの経路に限定。 |
| IF-03 | 端末C ↔ wpa_supplicant、VM内Unix制御ソケット | `LOGON`、`LOGOFF`、`STATUS`、イベント。要求口と監視口を分離。 |
| IF-04 | Controller ↔ hostapd、Switch内Unix制御ソケット | `ATTACH`、`STA <MAC>` と状態イベント。イベントに対応する現行ポートとSTA状態を照合。 |
| IF-05A | Controller ↔ カーネル、Netlink | rtnetlinkポート状態、nf_tablesの変更・ACK・ルール／集合読戻し。 |
| IF-05B | Controller ↔ ovsdb-server／ovs-vswitchd、専用Unixソケット | OVSDB JSON-RPCで構成とofportの解決。OpenFlowでFlowMod、Error、Barrier、Stats。 |
| IF-06 | 端末アプリA ↔ B、Switchデータパス経由 | UDP候補。試験ID、方向、連番、実受信を確認。 |
| IF-07 | ホスト ↔ 各VM、仮想シリアル／ローカルQMP | シリアルで操作・回収。QMPはKVM・仮想リンク等の実験操作。制御ソケットをアクセスL2へ公開しない。 |
| IF-08 | FreeRADIUS ↔ 監視アプリ、RADIUS内のプロセス・ファイル境界 | PID・終了ステータスとlinelog。証跡の集計に用いる。 |

[認証OSSの固定版調査](level0_step03_authentication_oss.md) · [QEMU 10.2.1 QMP](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json) · [OVS 3.3.5スキーマ](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.ovsschema)

## 9. 正常系・異常系シーケンス

正常系ではA/Bを各自認証し、両端の許可を確認した後に試験する。図の通知順は論理順。実パケット順とログ到着順は証跡で確認する。

```mermaid
sequenceDiagram
    participant E as 端末A
    participant H as hostapd
    participant R as FreeRADIUS
    participant C as Switch Controller
    participant D as データパス
    participant B as 端末B
    Note over C,D: 初期状態は双方向拒否 · SEC-01 / L0-T04
    loop AとBの独立した認証（Aの経路を例示）
        E->>E: メニュー開始・LOGON要求を受理
        E->>H: EAPOL / EAP · FUNC-02
        H->>R: Access-Request
        R-->>H: Access-ChallengeとEAPの往復
        R->>R: 身元確認成功を記録 · FUNC-02
        R->>R: 現行ポリシーで許可を記録 · FUNC-03
        R-->>H: Access-Challenge（TLS内の保護成功通知）
        H-->>E: EAP-TLS保護成功通知
        E->>H: データなしのEAP-TLS応答
        H->>R: Access-Request（端末応答）
        R-->>H: Access-AcceptとEAP-Success
        H-->>E: EAP-Success
        H-->>C: 状態変化通知
        C->>H: 現行STA状態を確認
    end
    C->>D: 両ポートの現在の認可を適用 · FUNC-04
    D-->>C: 応答と実ルール読戻し
    E->>B: A→Bの試験通信
    B->>E: B→Aの試験通信
    Note over E,B: 両端で実受信と試行IDを確認 · L0-T06
```

```mermaid
sequenceDiagram
    participant E as 端末A
    participant H as hostapd
    participant R as FreeRADIUS
    participant C as Switch Controller
    participant D as データパス
    alt 証明書検証失敗 · ABN-01
        R-->>H: Access-Reject（応答可能な場合）
        H-->>E: EAP-Failure候補
        C->>D: 拒否を維持
    else 身元確認済み・ポリシー拒否 · ABN-02
        R->>R: 身元確認成功と拒否理由を別々に記録
        R-->>H: Access-Reject
        C->>D: 拒否を維持
    else RADIUS無応答 · ABN-05
        H->>H: タイムアウト、判定不能
        C->>D: 新規許可なし
    else 成立後のLOGOFF・リンク断 · L0-T07
        E-->>H: EAPOL-Logoff（到達する場合）
        Note over H,C: hostapdイベントまたは独立したリンク監視で検知
        C->>D: 旧認証世代の許可を解除
        D-->>C: 遮断ルールの読戻し
    else 転送適用エラー · L0-T10
        D-->>C: エラーまたは応答不明
        C->>D: 許可を取り消し、遮断状態を確認
    end
    Note over C,D: 不確認は遮断済みと報告せず、実送信・pcap・統計で判定
```

[認証OSS経路](level0_step03_authentication_oss.md) · [RFC 3579](https://www.rfc-editor.org/rfc/rfc3579.html)

## 10. 信頼境界と保護対象

```mermaid
flowchart LR
    CA["発行者<br/>CA署名鍵・発行記録 · ASSET-02"]
    subgraph H["信頼する実行基盤 · SEC-04/05"]
        M["homelab運用者<br/>QMP・シリアル・イメージ・証跡"]
        subgraph E["端末境界 · ASSET-01"]
            A["A/Bの各ゲスト<br/>端末鍵は個別保管"]
        end
        subgraph S["Switch境界 · ASSET-03/04"]
            D["hostapd・Controller・転送面"]
        end
        subgraph R["認証サーバー境界 · ASSET-01/03"]
            V["FreeRADIUS<br/>サーバー鍵・登録台帳・ポリシー"]
        end
        A <-->|"アクセスL2 · 未許可入力を想定"| D
        D <-->|"隔離S–R · 共有秘密と応答検証"| V
        M -.-> A
        M -.-> D
        M -.-> V
    end
    CA -->|証明書・公開CA| A
    CA -->|証明書・公開CA| V
```

端末入力は許可前から信頼しない。Controllerが信頼するのは、権限を限定したhostapdの制御チャネルと確認済みのデータパス状態。ホスト管理者と各VMの特権は信頼する。ホスト、Switch、RADIUSの特権侵害時には、転送や記録の完全性が失われ得る。シリアル、制御ソケット、イメージ、鍵、ポリシー、pcapは役割に応じてアクセスを制限し、ログへ秘密や鍵素材を渡さない。 [要件定義 ASSET-01〜07・SEC-04/05](../01_requirements/requirements.md) · [STEP 02の収納・権限](level0_step02_network_design.md)

## 11. 脅威分析

| 脅威・要件 | Level 0の対策候補と検証 | 残る制約 |
|---|---|---|
| THR-01 · 未知端末・なりすまし | チェーンと鍵所有を検証し、登録済み証明書を許可する。MACやEAP Identity単独の判定を避ける。ABN-01・02を別試行で確認。 | 鍵を奪われた端末は失効が反映されるまで判別できない場合がある。 |
| THR-02 · 許可の誤適用・経路迂回 | 既定拒否、両端の現行世代に結合、管理経路分離、全方向の実ルール・pcap・統計を照合。 | バックエンド障害時の残存時間は実測待ち。 |
| THR-03 · 一般通信の盗聴・改変 | 既存LANから隔離し、合成データで試験する。 | Level 0のアクセスL2上の一般通信は平文。SEC-02は将来のMACsecで評価。 |
| THR-04 · 秘密鍵・CA鍵の漏えい | 端末別鍵、オフラインCA候補、専用権限、発行台帳。CRLまたは失効状態を扱う運用を比較。 | 失効反映期限、既存接続への即時適用、CA事故復旧は未決。 |
| THR-05 · Switch管理権限侵害 | 特権・制御ソケットの範囲を絞り、ホスト側pcapを独立して照合。 | 特権侵害を前提にした防護や端末間暗号化はOPEN-07。 |
| THR-06 · 記録欠落・改変・取り違え | 試験IDと世代で照合し、UTC差と単調時計を記録。生証跡のアクセス制限とハッシュを候補とする。 | ログに欠測がある場合は判定不能。保持・改変耐性はOPEN-05。 |
| THR-07 · RADIUS停止・経路遮断 | 新規許可を拒否し、前から有効な許可の期限、遮断、復旧再試行を観測。 | 期限と監視条件は試験仕様までに決める。 |
| THR-08 · 評価結果の再利用 | 将来は端末・認証世代・評価鮮度を揃えて認可へ入力。 | Attestationと連携した動作は別レベル。 |

[Phase 01の脅威と要求](../01_requirements/requirements.md) · [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) · [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html)

## 12. 鍵・証明書の配置と検証

| 保持先 | 配置・検証候補 |
|---|---|
| 独立した発行環境 | 試験専用CA署名鍵と、発行元・シリアル・端末・有効性を対応づけた台帳。候補は別PCまたはビルドPC内の隔離環境。CA署名鍵は試験VMへ配布しない。 |
| A/B | 個別の秘密鍵、clientAuth用証明書、公開CA。FreeRADIUSのチェーン・有効期限・期待DNS名（候補 `radius.level0.test`）を照合。プロセスだけが鍵を参照可能な設定を候補とする。 |
| FreeRADIUS | サーバー鍵、serverAuth用証明書、クライアント検証CA、証明書の登録台帳。チェーン・期限・鍵所有・用途と、発行元＋シリアル等に結合した許可を照合。失効確認はCRL等の候補を別に検証。 |
| SwitchとRADIUS | S–R専用の共有秘密。RADIUSのMessage-Authenticatorを要求し、採用した双方の検証動作をPoCで確認する。 |
| 証跡・Git | 公開可能な設定例、版、ハッシュ、匿名化結果。端末鍵、CA鍵、共有秘密、MSK等、資格情報入りイメージ、生の機密pcapは権限制限された保存先だけに置く。 |

基本プロファイルはTLS 1.3（RFC 9190）、`TLS_AES_128_GCM_SHA256`、ECDSA P-256、ECDHE P-256、SHA-256、HKDF-SHA256、X.509相互認証。リーフのBasic ConstraintsはCA=falseとし、用途別EKUとSANを確認する。信頼アンカーを除く全証明書を失効確認し、サーバーstaplingの実装を採用条件に含める。初回PoCでは端末の認証前IP経路を増やさず、stapleとRADIUS側のローカルCRLを評価する。詳細は[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)。IPやMACの値は証明書の所有を証明しない。 [RFC 5216](https://www.rfc-editor.org/rfc/rfc5216.html) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) · [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) · [FreeRADIUS 3.2.11 TLS検証実装](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/tls.c)

## 13. 認証・認可・転送許可の条件

| 独立する判定 | 状態と根拠 |
|---|---|
| 身元確認（ポート・認証世代ごと） | 未開始／実行中／成功／失敗／不明。RADIUS側は証明書チェーン・鍵所有等の検証記録を持つ。端末側の相互認証結果はEAPイベントと現状態で照合する。 |
| 認可判定（ポート・認証世代ごと） | 未判定／許可／拒否／期限切れ／不明。証明書が有効でも登録外・停止中は拒否する案。認証成功・認可拒否をサーバー記録で区別し、NASへはAccess-Rejectを返す候補。 |
| 転送ルール適用（方向別） | 遮断確認済み／適用中／許可確認済み／失敗／不明。許可の読戻しが終わるまで適用成功と報告しない。未確認または世代が変われば遮断へ収束させる。 |
| 一般通信（方向・試行別） | 未試験／実受信／不達／判定不能。送信記録、対向の実受信、pcapと実カウンタを照合。前の試行の成功は現在の状態を表さない。 |

転送許可の希望状態は、A/Bそれぞれについて「現行のリンク・ポート世代が有効」「信頼するNASの同一セッションに対する認証と許可が確認できる」「認可期限内」を満たす場合だけ開く。両方向のルール適用確認後、一般通信の試験成功を別に判定する。Controllerの通常制御は、hostapdが検証済みRADIUS応答に基づいて更新した現行STA状態を使う案。個別の身元検証とポリシーの理由はRADIUSが記録する。2つの証跡はそれぞれ収集し、診断ログの到着や文字列だけで転送許可を与えない。hostapdの状態だけで現行セッションへの結合を確認できない場合は許可を閉じて、追加の公開IPCやポート再同期を検討する。 [RFC 3579](https://www.rfc-editor.org/rfc/rfc3579.html) · [hostapd公式2.11配布](https://w1.fi/releases/hostapd-2.11.tar.gz) · [STEP 03の証跡・制御調査](level0_step03_authentication_oss.md)

## 14. システム状態遷移 · FUNC-02〜04・06、L0-T04〜07・10

以下は各判定の遷移を独立に表した図。上位条件を失った場合は、下流の判定を現在の世代に対して無効化する。試験結果は過去の証跡として保持する。

```mermaid
stateDiagram-v2
    state "端末ごとの身元確認 · FUNC-02" as Auth {
        [*] --> AuthIdle
        AuthIdle --> AuthRunning: EAP開始を観測
        AuthRunning --> AuthOK: 証明書検証を確認
        AuthRunning --> AuthFail: 検証失敗
        AuthRunning --> AuthUnknown: タイムアウトまたは記録不足
        AuthOK --> AuthIdle: 世代更新または切断
        AuthFail --> AuthIdle: 再試行準備
        AuthUnknown --> AuthIdle: 再試行準備
    }
    state "端末ごとの認可 · FUNC-03" as Policy {
        [*] --> Pending
        Pending --> Granted: 現行世代に許可
        Pending --> Denied: ポリシー拒否
        Pending --> PolicyUnknown: 応答なしまたは世代不明
        Granted --> Expired: 期限または失効
        Expired --> Pending: 新しい試行
        Denied --> Pending: 新しい試行
        PolicyUnknown --> Pending: 新しい試行
    }
    state "方向別の転送適用 · FUNC-04" as Forward {
        [*] --> FwdUnknown
        FwdUnknown --> Closed: 初期拒否を読戻し
        Closed --> Applying: 両端の有効な許可
        Applying --> Open: 許可ルールを読戻し
        Applying --> FwdError: 適用エラー
        Applying --> FwdUnknown: 応答喪失
        Open --> FwdUnknown: 条件喪失と遮断確認待ち
        FwdError --> FwdUnknown: 許可取消・再同期
    }
    state "方向・試行別の実通信 · FUNC-06" as Probe {
        [*] --> Untested
        Untested --> Received: 対向で該当試行を実受信
        Untested --> NotReceived: 実送信と受信なしを確認
        Untested --> Inconclusive: 観測欠落
        Received --> Untested: 次の試行
        NotReceived --> Untested: 次の試行
        Inconclusive --> Untested: 次の試行
    }
```

LOGONの応答は操作要求の受理。状態遷移を進めるのは現行試行のEAP観測。端末側のEAP-Successと、RADIUS側の証明書検証成功を同じ項目に上書きしない。たとえば未登録証明書では、サーバーの身元確認は成功、認可は拒否、端末側のEAPは失敗、データパスは遮断となり得る。再起動やポート再結合は新しい世代とし、以前の観測を転送許可に流用しない。 [wpa_supplicant 2.11公式配布](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz) · [FreeRADIUS 3.2.11 TLSモジュール](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/modules/rlm_eap/types/rlm_eap_tls/rlm_eap_tls.c)

## 15. 異常時のシステム動作と設計判断

| 状況 | 推奨候補・代替・制約 | 根拠と確認工程 |
|---|---|---|
| 起動直後の自動認証 | Switchに既定拒否を先に適用し、アクセスを隔離したまま端末の制御口を確立する。端末をLOGOFF状態にして照会し、明示開始を受けるまで認証フレームの交換を開かない案を優先する。リンクを開くことで状態が初期化される可能性を調べ、成立しなければ明示開始までSupplicantを起動しない案と比較する。 | STEP 05で運用順、STEP 07・08で起動からEAPOLを採取。 [STEP 03 認証開始](level0_step03_authentication_oss.md) · [QEMU set_link](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json) |
| LOGON受理と認証完了 | 受理・進行中・結果を別に表示する。受理してイベントが来ない場合はタイムアウトまたは不明。試行IDと状態読戻しで古いイベントを排除する。 | L0-T09。STEP 05・06でUI状態と時間を定義し、STEP 08・11で照合。 [wpa_ctrl公式資料](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) |
| LOGOFF・リンク断・異常停止 | Logoff到達、carrier喪失、仮想リンク断通知、hostapdの制御口断・再起動をそれぞれ検知候補とし、旧世代を無効にして両方向を閉じる。端末アプリ停止や物理キャリア維持時はLogoffが届かない場合があるため、有限の認可と再判定で残留を制限する。 | L0-T07、OPEN-04。STEP 05・06で検知と上限を定義し、STEP 09で実測。 [QEMU streamイベント](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json) · [hostap 2.11公式配布](https://w1.fi/releases/hostapd-2.11.tar.gz) |
| 正規証明書を持つ未登録端末 | 既定拒否案。証明書有効、未登録または停止中、Access-Rejectを別項目で記録する。`tls` のvirtual serverで検証済み属性を登録と照合し、ポリシー理由を残す経路を優先して調べる。 | ABN-02・SEC-01。STEP 06で証明書と登録方式、STEP 08で属性・拒否原因・応答を照合。 [FreeRADIUS 3.2.11 EAP設定](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/eap) |
| RADIUS停止・復旧 | 新しい要求は判定不能として許可を与えない。既存は両端の認可・適用・リンクが有効な間に限り継続する候補。期限失効後は遮断し、復旧後の明示的な再試行で新しい許可を得る。Controller障害とは別の事象として扱う。 | ABN-05〜07、ACC-05のLevel 0相当。STEP 06で有効期間と再試行、STEP 11で各ケースを別試行。 [Phase 02 SYS-001・002](../02_system_requirements/requirements.md) · [RFC 2865](https://www.rfc-editor.org/rfc/rfc2865.html) |
| Controller／転送制御異常時の残存許可 | 共通の候補は、認可期限を越えない有限のデータパス許可と、確認できない状態からの再開を禁止すること。許可更新は同世代と現在の有効性の確認を条件とする。Aはカーネル側集合の期限。Bはsecureとhard timeoutを併用し、ovs-vswitchd停止時はカーネルフロー残存を別評価する。両方式とも独立した監視でアクセスNICを閉じる案と比較する。復旧時は既定拒否を読戻した後に再認証する。 | L0-T10、THR-02。STEP 05・06で障害別の許容時間を定義し、STEP 09で連続トラフィックにより実測。 [nftables Netlink仕様](https://docs.kernel.org/netlink/specs/nftables.html) · [OVS 3.3.5 fail mode](https://github.com/openvswitch/ovs/blob/v3.3.5/vswitchd/vswitch.xml) · [Linux OVS datapath](https://docs.kernel.org/networking/openvswitch.html) |
| RADIUSとSwitchの認証セッションの紐付け | 制御はhostapdが当該ポート／STAで検証したRADIUS結果を起点にし、Switch起動世代、ポート世代、端末MAC、認証試行を結合する。診断ではNAS識別子、NAS-Port等の実際に出る値、Calling-Station-Id、時間窓、EAP交換とRequest/Responseの対を組み合わせる。RADIUS Identifier単独やMAC単独では世代を識別しない。相関が曖昧なら診断を不明とし、適用先の世代が不明なら許可を閉じる。ログで一意に追えない場合は、RADIUS発行の不透明なIDの伝達・公開IPCの可否を比較する。 | FUNC-06、SEC-05。STEP 05・06でキー候補を具体化し、STEP 08で再送・並行・遅着・再起動を測定。 [RFC 2865](https://www.rfc-editor.org/rfc/rfc2865.html) · [RFC 3579](https://www.rfc-editor.org/rfc/rfc3579.html) · [FreeRADIUS 3.2.11 linelog](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/linelog) |
| OSS採用版・修正状況 | hostap 2.11は照合版。後続版または配布元の修正済みパッケージを候補として、有線制御と修正の両方を照合する。FreeRADIUS 3.2.11はPoC候補。OVS/nftablesとカーネル、OpenSSLは実配布版・パッチとAPIを採用前に確認する。 | STEP 03の調査に基づき、STEP 07の取得・構築前に固定。 [追加調査の版とセキュリティ情報](level0_step03_authentication_oss.md) · [Switch比較の固定版](level0_step03_oss_selection.md) |
| 配布物の署名・ハッシュ | 信頼できる発行元鍵を確認し、公式署名または署名付きリポジトリと配布物のハッシュを照合する案。実測SHA-256と上流の署名確認は別項目として記録する。ソース、パッチ、ゲストイメージ、依存パッケージを同じ台帳に対応づける。 | SEC-04。STEP 07前に署名素材・対象を確定。 [hostap公式配布](https://w1.fi/releases/) · [FreeRADIUS公式リリース](https://www.freeradius.org/releases/) · [Ubuntuパッケージ管理](https://documentation.ubuntu.com/server/how-to/software/package-management/) |
| TLS暗号方式と証明書プロファイル | 12節のTLS 1.3プロファイルを先に検証。失効・保護成功・Exporter・ネゴシエーションの試験は[TLS 1.3追加調査・試験条件](level0_step03_tls13_profile.md)。TLS 1.3不成立時は原因と根拠を示し、ユーザー承認後のみTLS 1.2を独立試験する。 | SEC-01・03・04。STEP 06で試験条件、STEP 07・08で実ビルドと相互運用。 [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280.html) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) |

実装順の判断材料は、両方式で共通の試験を実行し、EAPOL配送、遮断中の漏えい、許可取り消しの実測上限、制御APIの安定性、観測性、実装・運用工数を比較して揃える。STEP 05では共通の状態管理と方式別の接続境界を設計し、比較のために必要なPoCの実施は後続STEPで承認を得る。 [STEP 03の比較試験 SW-01〜06](level0_step03_oss_selection.md)

## 16. ログ・エビデンス取得

| 採取点 | 記録項目 |
|---|---|
| 端末A/B | シリアルまたはゲストの操作・認証ログ。LOGON/LOGOFFの受理、EAPイベント、STATUS、試験の送信と受信の方向・連番。 |
| Switch | hostapdの現行STAとポートイベント、Controllerの希望・適用世代、適用応答と読戻し、方向別カウンタ。Aはnf_tablesのルール・集合、BはOVSDBのofportとOpenFlowルール・統計。 |
| RADIUS | 受信と結果のlinelog候補、本人確認の成否、ポリシー版と理由、応答種別、監視プロセスの稼働状態。 |
| QEMU・実データ | Switch側3 netdevのfilter-dump、必要時の両端pcap、切断イベント、データパスの実ルール。TLS 1.3のServerHelloの版・suite・groupと、OSSが観測した証明書・失効・保護成功を照合する。遮断判定は送信、対向の不達、カウンタを照合する。 |
| 共通manifest | 実施ID、ケースID、匿名化端末ID、ポート・試行世代、OS/OSS/カーネル・設定版、UTC、時刻差、採取点、証跡のハッシュ・参照先、合否・未実施・判定不能。 |

pcapの時刻はQEMU仮想クロックを含むため、ゲストUTCと直接同一視せず、対応するフレームとイベントで照合する。経過時間は可能な範囲で同一ノードの単調時計を使用し、時計差を測る。生の証跡は権限制限領域に置き、Gitには匿名化した要約とハッシュを置く。切断時は最後の有効受信と最初の遮断確認、測定間隔、欠測を記録する。保存期間と時刻誤差はSTEP 06の論点。 [QEMU 10.2.1 dump実装](https://github.com/qemu/qemu/blob/v10.2.1/net/dump.c) · [STEP 02の検証方法](level0_step02_network_design.md) · [STEP 03のlinelog案](level0_step03_authentication_oss.md)

## 17. 要求仕様とのトレーサビリティ

| 要求 | 設計での対応 | 後続試験・範囲 |
|---|---|---|
| FUNC-01・02、ACC-01、NORM-01・02 | 6・8・12・13節。試験PKI、資格情報の個別発行と登録、相互認証。 | L0-T01〜03、AUTH-02。802.1AR完全準拠は将来。 |
| FUNC-03・04、SEC-01、ABN-01・02、SYS-001・002、ACC-02・03 | 4・7・9・13〜15節。両端の認可、既定拒否と方向別の実適用、正規未登録を独立評価。 | L0-T02・04〜07・10・11、SW-02〜04。SYS・ACCのMACsec条件は持ち越し。 |
| FUNC-05、SEC-02、NORM-03・04、ABN-03 | 1・5・18節。リンク保護条件とデータパス差し替え境界を確保。 | 将来レベルで両リンクを個別に検証。 |
| SEC-03、ABN-04、ACC-04 | 11・12・15節。CRL等の候補、失効と未登録と証明書不正の区別。 | 採用方式とLevel 0での試験範囲はレビュー。 |
| SEC-04・05、FUNC-06、ACC-06・07 | 10・12・16節。鍵・信頼設定・ログを権限で保護し、観測相関。 | L0-T09〜11、AUTH-04、権限試験の条件はSTEP 06。 |
| FUNC-07、SEC-06、ABN-05〜07、ACC-05 | 9・14〜16節。判定不能、既存許可の期限、新規の明示試行。 | L0-T08と統合試験。MACsec込みの既存通信と復旧は将来。 |
| CON-01〜05、OPEN-01・02・05・06 | 2〜4・10・12・16節。独立4VM、CA、運用経路の分離、資料の取扱い。 | STEP 02 NET-01〜10とSTEP 07で基盤確認。 |
| NFR-01〜04 | 15・16節。接続開始から実受信、切り分け完了、停止中の継続と復旧を別々に測定。 | Level 0内の比較値。保護リンク込みの時間と実機目標は後続。 |
| FUNC-08、SEC-07、OPEN-07・08 | 11・18節。評価結果と現行セッションの結合、Switch内部のデータ保護を将来検討。 | 拡張検討。 |

[Phase 01の要求](../01_requirements/requirements.md) · [Phase 02のシステム要求](../02_system_requirements/requirements.md) · [未決事項](../01_requirements/open_issues.md) · [Level 0の試験候補](level0_codex_plan.md)

## 18. 将来レベルへの拡張とレビュー

- MKAとMACsecでは、認証・認可に両アクセスリンクの保護状態を加える。親NICで制御を処理し、復号側MACsec論理IFだけをBridgeまたはOVSへ加入させる候補。SA喪失、平文迂回、両方向の再暗号化を独立に検証する。 [IEEE 802.1AE](https://1.ieee802.org/security/802-1ae/) · [Linux v6.8 MACsec実装](https://github.com/torvalds/linux/blob/v6.8/drivers/net/macsec.c)
- 将来の接続ポリシーとAttestationは、セッション世代に紐づく追加の認可入力として検討する。評価の鮮度、不明・失敗時の扱い、限定通信、SAを維持したままの更新を別に設計する。 [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html) · [Attestationの設計検討](../design_studies/attestation_timing.md)
- RFCリポジトリの段階別計画に従い、Level 1以降の実装・試験条件は別途レビューする。 [段階別開発計画](https://github.com/ririmon22/RFC/blob/d4a4a0b658ca5e126e8cc03f7be16632e4784a07/implementation/RADIUS実験_段階別開発計画とシーケンス.md)

STEP 04のレビューでは、13節の判定境界と15節の故障時動作を重点とする。Level 3の確認質問は「有効な証明書を持つ未登録端末について、どの判定が成功し、何を根拠に一般通信を遮断したと判断するか」と「Controller停止後の残存許可を方式別にどう観測するか」。回答・評価・補足はレビュー後に記録する。STEP 05の着手、実装順、環境構築はそれぞれ該当する承認を待つ。
