# Remote Attestation の実施タイミング比較

> 本書は方式比較の履歴。新方針では方式CをPhase 4で採用し、試験範囲と依存関係は[端末間保護の設計](../development/e2e_architecture.md)に従う。

- 状態：設計検討中（方式未決定）
- 対象：IEEE 802.1X / RADIUS（EAP-TLS）/ MKA / IEEE 802.1AE / TPM・SPDM
- 目的：デバイス認証と健全性検証を組み合わせる際、Attestationをどの段階に配置できるか整理する。
- 本資料は選択肢の比較であり、既存の要件・レベル定義を変更しない。

## 1. 三つの候補

| 方式 | Attestationの実施時点 | Evidence交換経路 | 鍵素材のNASへの配送 |
|---|---|---|---|
| A | EAP-TLS / RADIUS認証成功後、MKA開始前 | MACsec確立前の限定経路（例：IP/TCP＋TLS） | 認証成功時に配送済みとなり得る |
| B | EAP-TLS / RADIUS認証成功後、MKA / MACsec確立後 | MACsec上の限定通信 | Attestation前に配送 |
| C | EAP認証処理中、最終Access-Accept前 | EAP内の拡張・トンネル等 | Attestation成功後に配送する設計 |

MKAはプロトコルであり、RADIUSがMKAやSAKを配送するわけではない。EAP由来MKAではEAP鍵素材とSession-ID等を利用して対向間でCAK/CKNを導出し、MKA Key ServerがSAKを生成・配送する。以下は一端末・一リンクの論理図で、A/Bの各端末に独立して適用する。RADIUSとVerifierは同一PCへの配置も可能だが論理責務は別。

## 2. 方式A：RADIUS認証後、MKA前

```mermaid
sequenceDiagram
    participant D as Supplicant
    participant S as Switch
    participant R as RADIUS
    participant V as Verifier
    D<<->>S: EAPOL / EAP-TLS
    S<<->>R: RADIUS / EAP中継
    R->>S: Access-Accept（鍵素材等）
    S->>D: EAP-Success
    Note over D,S: MKA起動を保留する独自制御
    rect rgb(255,236,183)
        Note over D,V: MACsec未確立・限定経路のみ利用
        V->>D: Challenge / nonce
        D->>D: TPM Quote・SPDM測定情報等の取得
        D->>V: Evidence（限定経路）
        V->>V: 署名・鮮度・期待値の検証
        V->>R: Attestation Result
    end
    alt 健全性評価成功
        R->>S: MKA開始許可（連携方法未決定）
        D<<->>S: MKA / SAK配送
        D->>D: SA設定
        S->>S: SA設定・一般通信許可
        D<<->>S: MACsec保護された一般通信
    else 失敗・不明
        S->>S: 一般通信拒否
    end
```

### 必要な設計
- MKAの自動起動を保留する仕組み（Supplicant・Authenticator双方の整合性）。
- MACsec未確立でもVerifierにだけ到達できる限定経路。通常の802.1X Uncontrolled Portで任意のIP/TCPを通せるとは仮定しない。
- 限定通信自体の機密性・完全性・相手認証（TLS等）、平文一般通信の迂回防止。
- 成功通知と認証セッションの結合、失敗・タイムアウト時の安全側処理。

### 制約
既存hostapのEAP成功後のMKA起動経路に改修が必要な可能性がある。MSKが既にSwitchに届くため「健全性未確認の端末に鍵素材を一切渡さない」方式ではない。

## 3. 方式B：MACsec確立後

```mermaid
sequenceDiagram
    participant D as Supplicant
    participant S as Switch
    participant R as RADIUS
    participant V as Verifier
    Note over S: 初期状態は一般転送拒否
    D<<->>S: EAPOL / EAP-TLS
    S<<->>R: RADIUS / EAP中継
    R->>S: Access-Accept（鍵素材等）
    S->>D: EAP-Success
    D<<->>S: MKA / SAK配送
    D->>D: SA設定
    S->>S: SA設定・限定転送
    rect rgb(255,236,183)
        Note over D,S: MACsec保護リンク上でVerifier向け通信のみ許可
        V->>S: Challenge（管理経路）
        S->>D: Challenge（MACsec）
        D->>D: TPM Quote・SPDM測定情報等の取得
        D->>S: Evidence（MACsec）
        S->>V: Evidence（管理経路）
        V->>V: 署名・鮮度・期待値の検証
        V->>R: Attestation Result
    end
    alt 健全性評価成功
        R->>S: 認可変更通知（方式未決定）
        S->>S: 一般転送許可
        D<<->>S: MACsec保護された一般通信
    else 失敗・不明
        S->>S: 一般転送拒否を維持
    end
```

### 必要な設計
- MACsec確立と一般転送の許可を独立させる。SA成立直後から一般通信が通る隙間を作らない。
- MACsec復号後に限定転送を強制する（ACL、VLAN、nftables、OpenFlow等は候補）。
- Verifierへの管理経路の保護。MACsecは端末～Switch間のリンク保護であり、Switch内部で平文となる。
- 認可変更方式（CoA、再認証、管理API等）とSA維持の可否を確認。
- 平文の物理IFを一般データ転送へ接続しない。

### 制約
健全性未確認段階でCAK/SAK・SAが成立する。鍵配布自体を健全性検証後に限定する要求には適さない。既存OSSのMKA自動起動は流用候補だが、限定転送と認可連携は未検証。

## 4. 方式C：EAP認証処理中（最終Access-Accept前）

```mermaid
sequenceDiagram
    participant D as Supplicant
    participant S as Switch
    participant R as RADIUS / EAP Server
    participant V as Verifier
    D<<->>S: EAPOL
    S<<->>R: RADIUS / EAP中継
    D<<->>R: EAPトンネル・証明書認証（Switch経由）
    rect rgb(255,236,183)
        Note over D,R: 拡張EAP方式内でEvidence交換（方式未確定）
        R->>V: 検証開始
        V->>R: Challenge / nonce
        R->>D: Challenge（EAP内・Switch経由）
        D->>D: TPM Quote・SPDM測定情報等の取得
        D->>R: Evidence（EAP内・Switch経由）
        R->>V: Evidence
        V->>V: 署名・鮮度・期待値の検証
        V->>R: Attestation Result
    end
    alt 認証・健全性評価成功
        R->>S: Access-Accept（鍵素材等）
        S->>D: EAP-Success
        D<<->>S: MKA / SAK配送
        D->>D: SA設定
        S->>S: SA設定・一般通信許可
        D<<->>S: MACsec保護された一般通信
    else 失敗・不明
        R->>S: Access-Reject
        S->>D: EAP-Failure
        S->>S: 一般通信拒否
    end
```

### 必要な設計
- Evidenceを運べるEAP方式・拡張を選定する。通常のEAP-TLSへ任意のSPDM/TCPデータをそのまま載せることはできない。
- TEAP等のトンネル方式も候補だが、Attestation交換の標準対応・実装対応・鍵導出互換性は別途確認する。
- EAPメッセージ分割、証明書・Evidenceサイズ、タイムアウト、Verifier応答待ちを設計する。
- Attestation成功まで最終EAP-SuccessとNASへの鍵素材配送を保留する。

### 制約
SupplicantとEAP Server双方の実装変更が必要な可能性が高い。選定するEAP方式がEAP由来MKAに必要な鍵素材とSession-IDを提供できることを確認する。

## 5. 比較

| 評価観点 | A：認証後/MKA前 | B：MACsec後 | C：EAP内 |
|---|---|---|---|
| 健全性確認前のMKA開始 | 保留 | 実行 | 保留 |
| 健全性確認前のSAK配送 | 禁止する設計 | あり | 禁止する設計 |
| 健全性確認前のMSKのNAS配送 | あり得る | あり | 保留する設計 |
| 一般通信の事前遮断 | 必要 | 必要 | 必要 |
| 既存EAP-TLSの流用 | 候補 | 候補 | 変更の可能性大 |
| 既存MKA自動起動の流用 | 制御変更の可能性 | 候補 | EAP方式互換性次第 |
| 限定IP通信経路 | MACsec前に必要 | MACsec上に必要 | 原則不要 |
| 想定実装難度 | 中～高 | 中 | 高 |
| 市販Switchでの実現 | MKA保留・限定経路の対応次第 | ACL/CoA等の対応次第 | EAP中継・対応方式次第 |
| Linux Switchでの実現 | MKA制御改修の可能性 | 転送制御・認可連携が必要 | EAP中継・対応方式次第 |

難度は相対的な設計上の見積もりであり、いずれも統合動作未検証。

## 6. 共通の検討事項

- 認証結果、Evidence、Attestation Result、MACsec接続を同一端末・同一セッションに結合する。別端末や過去の結果の流用を防止する。
- Verifierへの通信が認可待ちによって遮断される循環依存を避ける。
- SPDMは測定・認証等のプロトコルであり、TPM Quoteの交換方式や外部VerifierへのEvidence搬送を自動的に決めるものではない。ローカルSPDM測定の結果を外部へ搬送する方式と、外部Requesterによる直接SPDM通信方式を区別する。
- 証明書認証、健全性評価、リンク保護、一般転送許可を別の状態として扱う。
- Attestation結果の失敗・未確認・タイムアウト時は一般通信を拒否する設計候補とし、再検証等の挙動は別途定義する。
- 認可の粒度（共通ポリシー、個別端末間ポリシー）、VLAN採用、CoA採用、市販SwitchとLinux Switchの選択は本資料では確定しない。
- 健全性確認前に鍵素材・SAKを許容するか、一般通信の遮断のみを要求するかを先に決める。

## 7. 参照資料（規格確認の起点）

- IEEE 802.1X / 802.1AE
- [RFC 9190: EAP-TLS 1.3](https://www.rfc-editor.org/rfc/rfc9190.html)
- [RFC 7268: RADIUS Attributes for IEEE 802 Networks](https://www.rfc-editor.org/rfc/rfc7268.html)
- [RFC 5176: Dynamic Authorization Extensions to RADIUS](https://www.rfc-editor.org/rfc/rfc5176.html)
- [RFC 9334: RATS Architecture](https://www.rfc-editor.org/rfc/rfc9334.html)
- DMTF DSP0274（SPDM）、DSP0287（SPDM over TCP）
- TCG TPM 2.0 Library Specification

本資料は設計候補整理であり、規格適合性・製品の併用可否・OSSの固定バージョンでの実動作を確認した結果ではない。

## 8. 接続ポリシーの扱い（設計検討・未決定）

### 8.1 責務の分離

| 種別 | 判定対象 | 担当候補 | 根拠 |
|---|---|---|---|
| デバイス認証 | 証明書・認証セッションの正当性 | EAP Server / RADIUS | RFC 9190 |
| Evidence評価ポリシー | 署名、nonce、測定値、Reference Values | Verifier | RFC 9334 §4, §8 |
| 共通接続認可ポリシー | 認証結果とAttestation Resultを評価 | Relying Party（RADIUS側に配置する案） | RFC 9334 §4, §8 |
| 個別端末間接続ポリシー | AとBの組み合わせの許否 | 独自ポリシー管理 | システム固有の候補 |
| 転送強制 | 許可/隔離状態に従う実パケットの転送 | Switch | ACL/VLAN/フィルタ等の実装候補 |

RFC 9334は論理的な役割を定義するものであり、RADIUSにRelying Partyを実装することやSwitch制御方式を規定しているわけではない。

### 8.2 共通認可と個別ポリシーの比較

| 観点 | 全端末共通認可 | 個別端末間ポリシー |
|---|---|---|
| 一般通信 | 認証・健全性確認済み端末同士はすべて許可 | 両端末の認可に加え組み合わせを判定 |
| ポリシーの管理 | 共通ルールと許可/隔離プロファイル | 端末・グループ間の許可関係を追加管理 |
| 状態管理 | 端末・セッション単位で必要 | 同左 |
| Attestationとの結合 | 可能 | 可能 |
| 実現候補 | 共通Role、VLAN、ACL、許可済みIF集合 | ACL、OpenFlow、独自ルール管理 |
| 注意 | 共通の認可条件と端末別期待値は別物 | ポリシー更新権限・整合性も設計が必要 |

現時点の要求候補：RADIUS認証とAttestationが成功し、必要なMACsec保護が成立した端末は相互通信できること。個別ポリシーの要否は未決定。端末が増えても共通ルールを個別作成する必要はないが、各認証セッションの状態、鍵、Evidenceとの結合、許可プロファイルの適用は個別管理する。

### 8.3 Attestation実施時点との関係

| 状態 | A: MKA前 | B: MACsec後 | C: EAP内 |
|---|---|---|---|
| 未認証 | EAP等のみ | EAP等のみ | EAP内の認証・Evidence交換 |
| 健全性未確認 | MACsec前の限定経路、MKA保留 | MACsec確立、Verifier向け限定転送 | EAP完了・鍵素材配送を保留 |
| 健全性確認成功 | MKA、MACsec確立後に一般通信許可 | 転送認可変更 | 最終EAP成功、MKA、MACsec確立後に許可 |
| 健全性失敗/不明 | 一般通信禁止 | 一般通信禁止 | Access-Reject等、一般通信禁止 |

MACsec導入済みの構成を対象とする。EAPOL/MKPDUの必要な制御通信と一般データを区別する。VLANは必須ではない。方式Aの限定経路には独立した保護が必要。方式Bでは同じMACsecリンクで限定通信と一般通信を保護するが、Switch復号後とVerifierまでの経路は別途保護を設計する。方式Cは通常のEAP-TLSそのままでは実現を保証できない。

### 8.4 共通認可方式の論理シーケンス例（方式B）

```mermaid
sequenceDiagram
    participant A as Supplicant A
    participant S as Switch
    participant B as Supplicant B
    participant R as RADIUS / Relying Party
    participant V as Verifier
    Note over S: 初期状態は全端末の一般転送拒否
    A<<->>S: EAPOL / MKA
    S<<->>R: AのEAP-TLS認証・鍵素材配送
    Note over A,S: AのMACsec確立・限定転送
    B<<->>S: EAPOL / MKA
    S<<->>R: Bの独立したEAP-TLS認証・鍵素材配送
    Note over S,B: BのMACsec確立・限定転送
    A<<->>V: Challenge / Evidence（Switch経由）
    V->>R: AのAttestation Result
    R->>R: 共通認可条件をAに適用
    R->>S: Aの認可結果・セッション識別
    S->>S: Aを許可状態に変更
    A->>S: B宛て一般通信
    S->>S: B未認可のため遮断
    B<<->>V: Challenge / Evidence（Switch経由）
    V->>R: BのAttestation Result
    R->>R: 共通認可条件をBに適用
    R->>S: Bの認可結果・セッション識別
    S->>S: Bを許可状態に変更
    A->>S: MACsec保護された一般通信
    S->>S: 復号・送受信双方の認可確認・再暗号化
    S->>B: MACsec保護された一般通信
```

図は論理的な状態遷移例であり、EAPとMKAの厳密なパケット順序は第3節に従う。RADIUS/Verifierからの通知方式・適用完了確認は未選定。A/Bの両方向、ブロードキャスト、未知ユニキャスト、マルチキャストも未認可端末への漏えいを防止する必要がある。

### 8.5 Switch実現方式候補と設計根拠

| 方式 | 共通ルール適用方法 | 根拠資料 | 未確認事項 |
|---|---|---|---|
| 市販Switch / Dynamic VLAN | 許可・隔離VLANへの割当 | RFC 3580 §3.31 | MACsecとの併用、隔離端末同士の遮断、IP変更、再認証 |
| 市販Switch / ACL・Role | 共通ACL/Roleをセッションへ適用 | 製品固有仕様 | 双方向制御、ACL変更時のSA維持、CoAで変更可能な属性 |
| RADIUS CoA | 既存セッションの認可変更通知 | RFC 5176 | NAS側対応、セッション識別、ACK/NAK、再認証の要否 |
| Linux Bridge + nftables | MACsec論理IFの許可集合と限定転送 | nftables Bridge filtering | bridge/input/output/forward経路、管理経路、原子的更新 |
| OVS + OpenFlow | 入出力ポート等を使うフロー制御 | ovs-fields(7) | フラッディング制御、既存フロー削除、コントローラ停止時挙動 |

VLANを割り当てるだけでは隔離VLAN内の端末間通信を必ずしも防止できない。CoAに対応するだけではMACsec維持中のACL変更を保証できない。市販機種・ファームウェア・ライセンスごとに同時利用を確認する。自作Switchでもルール実装の成功を仮定しない。

## 9. エビデンス取得計画（試験未実施）

### 9.1 規格・実装根拠

| ID | 公式資料 | 根拠にできる範囲 |
|---|---|---|
| REF-01 | [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html) | VerifierとRelying Party、評価ポリシーの責務 |
| REF-02 | [RFC 3580 §3.31](https://www.rfc-editor.org/rfc/rfc3580.html#section-3.31) | 802.1XでのRADIUS VLAN割当の指針 |
| REF-03 | [RFC 5176](https://datatracker.ietf.org/doc/html/rfc5176) | CoA/Disconnect、動的認可のプロトコル（製品でのACL変更やSA維持保証ではない） |
| REF-04 | [Cisco Catalyst 9300 IOS XE 26.x eEdge integration with MACsec](https://www.cisco.com/c/en/us/td/docs/switches/lan/catalyst9300/software/release/26-x/configuration_guide/sec/b_26x_sec_9300_cg/eEdge_integration_with_MACsec.html) | 市販Switchの端末側MACsec/MKA機能の調査起点 |
| REF-05 | [Cisco Catalyst 9300 IOS XE 17.12 RADIUS configuration](https://www.cisco.com/c/en/us/td/docs/switches/lan/catalyst9300/software/release/17-12/configuration_guide/sec/b_1712_sec_9300_cg/configuring_radius.html) | CoA機能・既存セッション等の条件。REF-04とは版が異なり同時利用の証明にはならない |
| REF-06 | [nftables Bridge filtering](https://wiki.nftables.org/wiki-nftables/index.php?title=Bridge_filtering) | Linux Bridgeでのフィルタリング |
| REF-07 | [Open vSwitch ovs-fields(7)](https://www.openvswitch.org/support/dist-docs/ovs-fields.7.html) | OpenFlow/OVSで利用するパケットフィールド |

確認日：2026-12-02。REF-03はRFC番号と参照先を記載したが本文の取得に失敗したため、節ごとの精査は未完了。他資料は公開ページの該当内容を確認。採用版の仕様・ソース・設定値の照合は別途実施する。IEEE/DMTF/TCGの条項番号は未照合であり推定記載しない。

### 9.2 取得対象

| 観測位置 | 取得証跡 | 確認内容 |
|---|---|---|
| Supplicant A/B | アプリログ、wpa_supplicantイベント、送受信結果 | 認証結果、送信要求、実受信、セッション |
| 物理リンクA/B | pcap（EAPOL/RADIUS経路は別観測、MKA、MACsec EtherType 0x88e5） | 順序、暗号化フラグ、平文一般通信の有無 |
| MACsec論理IF | 必要最小限のpcap、SA状態・統計 | Tx/Rx SA、PN、復号後の転送対象 |
| RADIUS | Access-Accept/Reject、認証ID、認可判定ログ | 判定根拠・セッション、鍵属性の存在のみ |
| Verifier | nonce、Evidence識別子/ハッシュ、測定値照合・署名検証結果、Result ID | 鮮度、正当性、期待値版、結果との結合 |
| Switch | ポート/Role/VLAN/ACL・フロー状態、許可/拒否カウンタ、更新時刻 | 転送強制、適用成功/失敗、SA維持 |
| RADIUS-Switch管理経路 | 認可通知/応答（CoA採用時はACK/NAK等） | 対象セッション、通知と適用完了の差 |

Linuxでの診断候補：ip macsec show、ip -s macsec show、nft list ruleset、ovs-ofctl dump-flows。市販Switchでは採用機種のshowコマンド/監視APIを使用する。診断CLIは通常運用の自作C制御と区別する。

### 9.3 試験マトリクス

| 試験ID | 条件・操作 | 合格条件 | 必須証跡 |
|---|---|---|---|
| AT-01 | 方式Aで認証成功・検証保留 | MKA開始/SA登録なし、限定通信のみ | EAP/MKA pcap、SA状態、Verifier通信結果 |
| AT-02 | 方式Bで認証成功・検証保留 | MACsec成立、Verifier通信可、一般通信不可 | SA、両物理リンクpcap、転送拒否カウンタ |
| AT-03 | 方式Cで検証保留 | 最終Accept/EAP-Success・鍵素材配送なし | EAP/RADIUS pcap、サーバログ |
| AT-04 | 各方式で検証失敗・タイムアウト | 一般通信不可、方式ごとの鍵状態を維持/抑止 | 判定ログ、SA状態、送受信ログ |
| AT-05 | A/Bとも認証・検証成功 | 双方向一般通信可、MACsec使用時は平文迂回なし | 両端の送受信、物理pcap、SA統計 |
| POL-01 | Aのみ認可、B未認可 | A→B、B→Aとも一般通信不可 | 送信実績、受信側pcap、拒否カウンタ |
| POL-02 | Bの検証成功後、共通認可へ遷移 | 個別ペア登録なしにA/B双方向通信可 | 共通ルール設定、セッション状態、通信結果 |
| POL-03 | Bの認証または検証失敗 | Bの一般通信拒否、Aの既存認可に誤影響なし | 両端状態・判定・遮断結果 |
| POL-04 | B宛てbroadcast/multicast/未知unicast、IPv4/IPv6/ARP等 | 未認可Bへの一般データ漏えいなし（必要な限定制御通信は別定義） | 送受信pcap、ルールとカウンタ |
| POL-05 | 平文一般フレーム送信 | 保護必須リンクで一般転送拒否 | 物理/論理IFpcap、受信側pcap |
| POL-06 | 別端末/旧セッションの検証結果を入力 | 認可されない | セッション紐付け失敗ログ、遮断 |
| POL-07 | 認可更新失敗・通知欠落・再接続 | 未確認状態で許可しない | 通知/応答、実ルール、通信結果 |
| POL-08 | 認可変更の前後で連続送信 | 許可前・遮断後の漏えいなし、変更遅延を測定 | 時刻付き連続送受信、ルール更新、pcap |
| POL-09 | MACsec確立済み状態でACL/Role変更 | 一般通信条件を満たし、SA維持/再確立の実挙動を記録 | 更新前後SA/SCI/PN、MKA pcap、通信中断時間 |
| POL-10 | 個別ポリシー方式を選ぶ場合のみA-B拒否条件設定 | 両者認可済みでも指定組み合わせを拒否 | ポリシー版、適用ルール、正負疎通 |

各方式・採用機能に対応する試験のみ実施する。未採用はN/Aと理由を記録する。遮断遅延の許容値は要求仕様で別途定義する。送信失敗やping失敗だけではSwitchが遮断した証明にならないため、送信側・受信側・Switchカウンタを突き合わせる。

### 9.4 保存形式・再現性

保存先候補（未作成）：

```text
evidence/<run-id>/<test-id>/
  manifest.md
  supplicant-a.log
  supplicant-b.log
  radius.log
  verifier.log
  switch-before.txt
  switch-after.txt
  link-a.pcapng
  link-b.pcapng
  result.md
  SHA256SUMS
```

manifestには試験ID、実施日UTC/時差、時刻同期状態、機器型番・firmware、OS/Kernel、OSS版/commit、設定ハッシュ、ポリシー版、匿名化端末ID、認証セッションID、Result ID、採取位置・フィルタ・開始終了時刻を記録する。ログ相関用IDは実装に応じて定義し、RADIUS Identifier単体を永続セッション識別子にしない。resultには期待値、実測値、PASS/FAIL/N/A/未実施、根拠ファイルと該当パケット番号/ログ行、制約を記録する。

秘密鍵、MSK/CAK/ICK/KEK/SAK、RADIUS共有秘密、復号用鍵をログやGitに登録しない。RADIUS pcapや復号後pcap、Evidenceには機密情報が含まれ得るためアクセス制御された保存先に保管し、Gitには匿名化した証跡概要・ハッシュ・参照先を残す。生データのGit登録は既定としない。

**現時点では全試験未実施。共通認可/個別ポリシー、A/B/C、VLAN/ACL、Switch製品、CoA採用は未決定。既存要求・Level定義は変更しない。**

