# Remote Attestation の実施タイミング比較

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
