# 開発方針移行と端末間保護の設計

Phase 0は既存Level 0のSTEP 01〜12を継続する。Phase 1〜6は設計方針と検証ゲートを定めた段階。旧STEP 01〜17の要求承認、旧工程の番号、過去の測定結果は履歴として保持する。新しい開発Phaseの番号は旧工程番号とは独立する。

## 構成と信頼境界

```mermaid
flowchart LR
  A["A: wpa_supplicant / MKA / Linux MACsec"]
  S["Switch: Authenticator / 転送制御"]
  B["B: wpa_supplicant / MKA / Linux MACsec"]
  R["FreeRADIUS: EAP Server / 評価・鍵配送"]
  A <-->|独立アクセスL2| S
  B <-->|独立アクセスL2| S
  S <-->|専用L2のRADIUS UDP| R
  A <-.->|論理A–B MKAとMACsec · SYS-003| B
  A <-.->|A固有TLSトンネル · SYS-004〜006| R
  B <-.->|B固有TLSトンネル · SYS-004〜006| R
```

実線は既存QEMUのUnix Socketによる3 L2リンク。A・B間の論理経路はSwitch経由とする。Phase 0はLinux Bridge＋nftablesとOVS＋OpenFlowの候補を維持。Cの統括アプリ、wpa_supplicant、hostapd、FreeRADIUS、専用OpenSSLを利用し、MACsecは端末側Linux Kernel、MKAは既存OSSを最大限利用する。wpa_supplicantとFreeRADIUSのソース改修は承認済みPhase内で可能。RadSecは必須対象外。RADIUS/UDPは専用のS–R経路、NAS制限、Message-Authenticatorを前提とし、共通CAKをRADIUS属性へ載せずEAPのTLS内部で保護する。

| 分離する責務 | 方針 |
|---|---|
| 認証と認可 | 端末は各自のX.509とEAPセッション、RADIUSは身元・接続判断、Switchは適用。認証成功、認可成功、データパス適用成功、保護成立、実通信成功を独立に記録する。 |
| Switch制御と暗号処理 | 認証用EAPOLはポートのAuthenticatorへ、MKA用EAPOLは対象端末間の論理L2のみへ。EtherTypeで一括許可せずEAPOL種別、ポート、宛先、認可世代で制御する。S–Rはアクセス側Bridgeから分離する。SwitchではMACsecを復号せず、鍵の保持やSAの設定もしない。 |
| 端末カーネルとユーザー空間 | 既存MKAがPeer検出、Key Server選出、ICK・KEK導出、SAK生成・配送を実施。端末KernelがSAと保護データパスを提供。通常IP通信はMACsec IFに限定し、下位IFの平文一般通信経路を閉鎖する。 |
| 証拠の生成と評価 | Phase 4でA/BがAttester、評価機能がVerifier、FreeRADIUSの接続ポリシーがRelying Party。論理責務を分けたうえで、初期PoCでは同じサーバーで運用できる。模擬Evidenceは試験用署名、Nonce、Reference Valueの評価を確認する。 |
| セッション鍵と共通鍵 | MSK-A・MSK-Bは別のEAPセッションの成果。共通CAKはPhase 1では事前設定、Phase 5ではサーバーの承認済み乱数APIで生成し、CKNで識別する。CAKを同じにするためにMSKを変更しない。SAKはMKA Key Serverが扱う。 |

802.1Xはアクセス制御とMKA、802.1AEはMACsec、RFC 9190はPhase 0のEAP-TLS 1.3、RFC 9930はPhase 3のTEAP候補、RFC 9334は評価役割の参照モデル。Phase 3では候補の固定版ソース、TLS 1.3対応とCrypto-Binding、標準TLVと許容される拡張手段を照合する。独自TLVや内部方式を通常のEAP-TLSに追加する設計は採らない。既存TLS・署名・乱数APIを使用する。 [IEEE 802.1X](https://1.ieee802.org/security/802-1x/) · [IEEE 802.1AE](https://1.ieee802.org/security/802-1ae/) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) · [RFC 9930](https://www.rfc-editor.org/rfc/rfc9930.html) · [RFC 9334](https://www.rfc-editor.org/rfc/rfc9334.html)

## Phase 3〜5の制御設計候補 · SYS-004〜006

```mermaid
stateDiagram-v2
  [*] --> Closed
  Closed --> PeerAuthenticated: TLSと端末証明書を検証
  PeerAuthenticated --> Appraised: セッション結合済みEvidence合格
  Appraised --> KeyPending: 両端の評価が有効で同一ペアに配送
  KeyPending --> Authorized: 両端受領確認・最終EAP結果・認可
  Authorized --> Protected: MKAと双方向SA成立
  Protected --> Forwarding: 承認世代の転送適用と受信確認
  PeerAuthenticated --> Closed: 失敗・期限超過
  Appraised --> Closed: 片側不成立
  KeyPending --> Closed: ACK欠落・不整合
  Protected --> Closed: 失効・再認証失敗
  Forwarding --> Closed: 認可または保護喪失
```

Phase 3の形式候補は版・型・識別子・長さを持つ境界付きメッセージ。Phase 4ではChallenge、Evidence、評価結果を一試行に相関し、Nonce再利用、署名不正、別端末・別セッションのEvidence、基準不一致を拒否する。Phase 5の鍵配送はペアID、認証セッション、鍵世代、期限とACKを関連付ける。両端が揃わないときは配送開始条件または転送条件を満たさない。先に受領した端末の保留鍵は期限で破棄し、古いACKで再適用しない。両EAPセッション待合せとEAP再送の両立、再認証中の新旧世代切替、取消し通知が届かない場合の上限をPhase 5で決める。秘匿鍵の値は診断から除外する。

## 再利用と実施済み範囲

| 成果 | 再利用と制約 |
|---|---|
| STEP 01〜06 | homelab調査、QEMU設計、固定版OSS調査、C・IPC・状態管理設計、TLS/PKIとLevel 0試験IDを再利用。旧Switch終端方式の将来図・鍵配置はこの設計に置き換える。 |
| STEP 07-A | 4VMのKVM、Ubuntu 24.04 Switch／Ubuntu 22.04 RADIUS／AlmaLinux A・B、3本のUnix Socket、シリアル、QMP、qcow2、pcapを再利用。ソケット実断時のcarrier維持、QMP監視の責務分離、時刻ドリフトは継続課題。 |
| STEP 07-B | wpa_supplicant 2.12、hostapd 2.12.1、専用OpenSSL 3.5.10、nftables/libmnl/libnftnlをビルド・測定済み。OVS 3.7.1のユーザー空間OVSDB／OpenFlow補助試験済み。OVS Kernel Datapathは脆弱性評価待ち。両方式の最終選定は未決。 |
| STEP 07-C | FreeRADIUS 3.2.11の限定改修と専用OpenSSL 3.5.10でOCSP Stapling、保護成功前の登録認可、A/Bの独立したEAP-TLS 1.3を4VM実配線で確認した。4系とhostapd内蔵RADIUSは比較証跡として再利用する。STEP 07-Cは条件付き合格。Phase 0では仮採用とし、RFC 9190の異常経路、改修の安全性、失効情報の運用を継続管理する。 [実測と残件](level0_step07c_radius_feasibility.md) |
| ローカル資産 | `run-07a-*`、`run-07b-*`、`run-07c-01` と署名・実測証跡を維持。07-Cの停止記録は未確認。作業コピーの取得や再起動時は状態を確認し、元のoverlay・ISO・証跡を保持する。 |

## Phase 0の残作業

1. **STEP 08は条件付き合格。** A/B独立セッション、混在ケース、証明書の異常、Cからのイベント／状態取得を実測した。FreeRADIUS 3.2.11限定改修の仮採用条件は継続する。 [試験対応と残件](level0_step08_eap_tls_demonstration.md)
2. **STEP 09は条件付き合格。** Linux Bridge＋nftablesの実配線で両端未認証・片側・両側認証、LOGOFF、リンク操作、監視失敗、旧認可の拒否を検証した。 [実測と残件](level0_step09_datapath_poc.md)
3. **STEP 10・11は条件付き終了。** 製品アプリの同時稼働と統合試験の主要機能を確認した。詳細設計との差分、未達試験、Phase 1への移行条件は[STEP 12最終評価](level0_step12_final_evaluation.md)を参照。

## 後続の依存関係と未確認事項

- **Phase 1→2。** wpa_supplicantの有線EAPとMKAの同居条件、端末KernelのMACsec/Netlink機能、EAPOL予約マルチキャストの扱いを固定版で確認する。Switch方式ごとにMKA透過、未知ユニキャスト・ブロードキャストの隔離、暗号文のMTUとオフロード設定を確認する。
- **Phase 3→4→5。** TEAP等のTLS 1.3、暗号結合、拡張コード点、識別子を確定後に評価を実装。鍵配送へ進むにはPhase 1のMKA登録IFとPhase 2の閉鎖確認も必要。MACsecの暗号スイート、リプレイ窓、鍵寿命は詳細設計で決定する。
- **Phase 6。** BSH-G08MBの公式資料には802.1XとEAPOL透過が記載される一方、マニュアルはEAPOL透過の動作を802.1X無効時と注記する。認証ポート上でのMKA共存は重要な未確認事項。型番・ファームウェア別に標準機能の範囲で試験し、成立しない場合は製品候補または責務配置の見直しをレビューする。独自ファームウェアを前提としない。 [I-O DATA仕様](https://www.iodata.jp/product/lan/switch/bsh-gmb/spec.htm) · [I-O DATAマニュアル](https://www.iodata.jp/lib/manual/bsh-gxxm/index.html)

[要求](../02_system_requirements/requirements.md) · [ロードマップ](../../ROADMAP.md) · [検証計画](e2e_verification_plan.md)

接続中の再確認の要件・実装境界・試験状況は [Phase 5 接続中の再確認](phase5_periodic_recheck.md) を参照。
