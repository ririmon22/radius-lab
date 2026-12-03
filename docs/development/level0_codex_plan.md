# Level 0 — QEMU開発指示書

> この計画は開発[Phase 0](../../ROADMAP.md)に適用する。Phase 1以降の設計と07-C再開条件は[端末間保護の設計](e2e_architecture.md)を参照。
状態：開発計画案。各STEPの承認を経て実施する。実装・試験未実施。

## 1. 目的と範囲
IEEE 802.1X + RADIUS + EAP-TLSによって端末を相互認証（SupplicantとEAP Server間）し、認証済みA/B間のみ一般通信可能であることを実証する。実機では市販802.1X Switchを使用する想定。QEMUではLinux Switchを代替とし、実機との同等性を仮定しない。MKA、MACsec、Remote Attestation、個別端末間ポリシー、独立したセキュリティ運用、暗号強度拡張は対象外。試験用X.509とIEEE 802.1AR完全準拠は区別する。

## 2. 構成候補
```mermaid
flowchart LR
 A[Supplicant A / AlmaLinux 8系] --- S[Linux Switch / Ubuntu 24.04]
 B[Supplicant B / AlmaLinux 8系] --- S
 S --- R[RADIUS / Ubuntu 22.04]
```
QEMUの独立したL2リンクをA-S、B-Sに設ける。S-Rは管理用経路。端末間の直接経路、管理NICを経由した迂回を禁止する。OS版、VM数・資源配分、TAP/仮想リンク方式はホスト調査後に決定。既存ホストネットワークを変更する前に承認を得る。

|役割|OSS候補|自作C機能|
|---|---|---|
|A/B|wpa_supplicant、wpa_ctrl、OpenSSL（OSS依存）|メニュー、認証開始/停止、イベント・状態監視、一般通信Socket|
|仮想Switch|hostapd、Linux Bridge、nftables等|Authenticator監視、転送許可状態管理、データパス制御|
|RADIUS|FreeRADIUS、OpenSSL|起動・停止、認証結果観測|
|試験|tcpdump等|エビデンス整理|

OSSは公開API・IPCで制御する。通常操作はCLI呼び出しで実装しない。診断・ビルドCLIは許可。OSS内部の暗号処理は流用し、改修は必要性と根拠をレビューしてから実施。ソース固定、個別ビルド、専用OpenSSL利用は候補であり、版と依存関係は未確定。OS標準OpenSSLを上書きしない。

## 3. 正常系シーケンス
```mermaid
sequenceDiagram
 participant A as Supplicant A
 participant S as Linux Switch
 participant B as Supplicant B
 participant R as RADIUS
 Note over S: 初期状態は一般通信拒否
 A->>A: メニューで認証開始
 A<<->>S: EAPOL / EAP-TLS
 S<<->>R: RADIUS / EAP中継
 R->>S: Access-Accept
 S->>A: EAP-Success
 S->>S: Aの認可状態を適用
 B->>B: メニューで認証開始
 B<<->>S: EAPOL / EAP-TLS
 S<<->>R: Bの独立認証
 R->>S: Access-Accept
 S->>B: EAP-Success
 S->>S: Bの認可状態を適用
 A->>S: 一般通信（平文）
 S->>B: 認証済み端末間のみ転送
```
論理図であり、パケット順序と制御イベントは採用版で確定する。hostapdの成功だけでLinux Bridgeが遮断を強制すると仮定しない。開始前からデータパスを拒否し、両方向・broadcast等も含め未認証端末への迂回を防止する。

## 4. STEPとゲート
|STEP|作業|成果物・合格条件|
|---|---|---|
|01|homelabの現状調査|OS、CPU、KVM、QEMU、メモリ、空き容量、権限、既存ネットワークの確認。無断導入なし|
|02|仮想環境・ネットワーク設計|トポロジ、NIC、IP、経路、資源配分、隔離と復旧方法のレビュー|
|03|OSS実現性調査|固定版、取得元、ハッシュ、機能、API、依存関係、ビルドオプション|
|04|システム基本設計|要求との対応、機能配置、信頼境界、正常/異常シーケンス、遮断条件|
|05|ソフトウェア基本設計|プロセス、モジュール、IPC、状態遷移、メニュー、ログ、イベントループ|
|06|詳細設計・試験仕様|関数・型・引数・戻り値・エラー、設定値根拠、試験IDと期待値|
|07|環境構築|QEMU起動、仮想リンク、OSSビルド、試験用PKI、構築再現手順|
|08|EAP-TLS単体PoC|正規/不正証明書、サーバ証明書検証、Access-Accept/Rejectの実測|
|09|転送制御PoC|両端未認証、片側認証、両側認証、切断時の実データパス検証|
|10|自作C実装|A/B共通実行ファイルとSwitch/RADIUS統括、メニュー・ログ・一般通信|
|11|統合試験|正常/異常/再接続・RADIUS停止等、実測結果と証跡|
|12|報告・レビュー|要求追跡表、未達・制約、再現手順、実機移行課題。ユーザー合否判定|

各STEP開始前に目的、候補、根拠、影響、合格条件を提示し承認を得る。STEP内での実装・デバッグ・再試験は承認範囲で反復する。完了後は成果物・実測結果・未達・次候補を提示し、次STEPの承認を待つ。既存要求仕様の未承認部分や矛盾は先に報告し、承認なしに上書きしない。

## 5. 試験候補
|ID|条件|期待結果|
|---|---|---|
|L0-T01|A/B正規証明書|各端末でEAP-TLS成功|
|L0-T02|端末証明書不正|認証失敗、一般通信拒否|
|L0-T03|サーバ証明書不正・名前不一致|Supplicantが拒否|
|L0-T04|両端未認証|双方向一般通信拒否|
|L0-T05|Aのみ認証|双方向一般通信拒否|
|L0-T06|A/B認証成功|双方向一般通信成立|
|L0-T07|認証停止/リンク断|対象セッションの転送許可解除|
|L0-T08|RADIUS停止中の新規認証|新規許可なし。既存認証の挙動は要求に従って評価|
|L0-T09|メニュー操作|実際の認証イベント・結果表示と一致|
|L0-T10|転送制御プロセス障害|意図しない許可なし。残存許可の扱いは設計で定義|
|L0-T11|ARP・IPv6・broadcast・管理経路|未認証端末への一般通信漏えい・迂回なし|

実験の初期状態、試験用IP、証明書条件、タイムアウト、観測点は詳細設計で固定する。ping失敗だけを遮断成功の証明にしない。

## 6. エビデンス
認証pcap、RADIUSログ、端末送受信、Switch実ルールとカウンタを相関。試験ID、実施日時、OS/OSS版、設定ハッシュ、観測点、実測値、PASS/FAIL/未実施、証跡の該当行/パケット番号を残す。秘密鍵、共有秘密、鍵素材、生の機密pcapはGitに登録しない。機密証跡はアクセス制御されたローカル保存先に置き、Gitには匿名化結果とハッシュ・参照先のみ。実測なしでPASSと記載しない。

## 7. 資料と初回指示
- [要件定義](../01_requirements/requirements.md)
- [システム要求仕様](../02_system_requirements/requirements.md)
- [Attestation比較（今回対象外）](../design_studies/attestation_timing.md)
- [技術教材・段階別開発計画](https://github.com/ririmon22/RFC)
- [共通エージェントルール](../../AGENTS.md)

Codex初回指示：「AGENTS.mdとdocs/development/level0_codex_plan.mdを読み、既存要求・ロードマップを確認し、STEP 01のhomelab環境調査から開始してください。既存設定の変更・パッケージ導入はまだ行わず、調査結果、制約、次STEPの候補を提示してください。」

本資料は設計・実装の完了報告ではない。採用OSS版、実機対応、QEMU/KVM利用可否は未確認。
