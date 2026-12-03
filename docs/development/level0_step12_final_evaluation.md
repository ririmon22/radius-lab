# Phase 0 STEP 12 最終評価

評価基準はコミット `26388ac` と、ユーザーによるSTEP 11の条件付き終了。**隔離QEMU上でPhase 0の主要機能は成立。Phase 0全体の完了承認とPhase 1への移行は保留。** この評価では既存証跡を照合した。試験結果は取得時のゲスト、OSS、設定、試験条件に適用する。

## 最終検証構成

```mermaid
flowchart LR
  subgraph H["homelab QEMU/KVM · CON-01・02・05"]
    A["Supplicant A · AlmaLinux 8.10<br/>C app ＋ wpa_supplicant"]
    B["Supplicant B · AlmaLinux 8.10<br/>同じCソース・別設定・別PKI"]
    subgraph S["Switch · Ubuntu 24.04"]
      NAS["hostapd · 802.1X Authenticator"]
      C["Switch Controller · SEC-01"]
      D["Linux Bridge ＋ nftables · 既定drop"]
      NAS -->|STA・イベント| C
      C -->|rtnetlink・nf_tables| D
    end
    R["RADIUS · Ubuntu 22.04<br/>radius_controller ＋ FreeRADIUS"]
    A -->|A–S Unix stream / EAPOL| NAS
    B -->|B–S Unix stream / EAPOL| NAS
    NAS <-->|S–R Unix stream / RADIUS UDP 1812| R
    A <-->|A–Sと同じNIC / 試験データ| D
    B <-->|B–Sと同じNIC / 試験データ| D
    Q["仮想シリアル・QMP・Switch側filter-dump"]
  end
```

A/Bのベースは共用可能で、VMのoverlay・instance-id・試験証明書は別々。S–Rを独立させ、A/Bの直接リンクと別管理経路を設けない。図のEAPOLと試験データは各アクセスNICを共有する。Phase 0の一般通信は平文の試験データ。SYS-001／002に含まれるMACsec保護条件の検証は後続Phaseで扱う。[QEMU設計](level0_step02_network_design.md) · [構築結果](level0_step07_environment_build.md) · [確定済みの後続構成](e2e_architecture.md)

### 認証・認可・転送

```mermaid
sequenceDiagram
    participant P as A/B端末
    participant N as hostapd
    participant R as FreeRADIUS
    participant C as Switch Controller
    participant D as nf_tables
    C->>D: 起動時の閉鎖と読戻し SEC-01
    loop A/Bそれぞれ独立した試行
      P->>N: 明示開始・EAPOL
      N<<->>R: RADIUS/EAP-Message
      Note over P,R: EAP-TLS 1.3による双方の証明書検証
      R->>R: 証明書登録の確認・保護成功通知の条件判定
      alt 登録許可
        R-->>N: Access-Accept・独立認可とSession-Timeout
        N-->>P: EAP-Success
        N-->>C: STA認証状態・試行識別子・認可・残り期限
      else 認証または登録拒否
        R-->>N: Access-Reject
        N-->>P: EAP-Failure
      end
    end
    alt 双方の現世代の認証・認可・期限が有効
      C->>D: 最大3秒の許可リース・読戻し
      P<<->>D: 双方向試験送受信を独立に判定
    else 拒否・欠測・期限切れ
      C->>D: 許可しない・閉鎖
    end
```

正規未登録は登録判定で拒否する。独立した転送認可がdenyの場合、認証成功の表示があってもデータパスは閉鎖する。RADIUS停止で新規接続が判定不能の場合も閉鎖。成立済み通信は有効な状態で観測できた間だけ継続した。試行識別子を再利用せず、古いSTA観測で期限を延長しない。[設計と実装](level0_step10_admission_integration.md) · [成立済み通信の実測](level0_step11_continuity.md)

### ソフトウェアと採用版

| 層 | 使用版と責務 | 独自改修・制約 |
|---|---|---|
| Supplicant | `src/supplicant`。A/B共通Cソース。wpa_supplicant 2.12とwpa_ctrl Unix IPCで開始、停止、状態を監視。UDP試験機能を保持 | 有線ドライバ、EAP-TLSを既存OSSに委譲。運用試行ではwpa_supplicantを別プロセスとして専用ゲスト側から監督 |
| Authenticator | hostapd 2.12.1、有線、外部RADIUS。認証中継とRADIUS応答検証 | [NAS観測パッチ](../../patches/step10/hostapd-2.12.1-radius-admission.patch)で検証済み応答の認可・期限をローカルSTAで供給。RADIUSの診断ログを転送許可に使用する経路はない |
| Switch | `src/switch`。STAワーカー、認可とリース判定、rtnetlinkリンク監視、Netlinkバッチと状態読戻し。Linux Bridge、Noble 6.8.0-151-generic、nft 1.0.9-1ubuntu0.1、libmnl 1.0.5-2build1、libnftnl 1.2.6-2build1 | Linux Bridge＋nftablesをPhase 0の先行方式として採用。転送ルールはCからlibmnl/libnftnlで操作。nft CLIは構築・診断に使用。OVS 3.7.1はユーザー空間の比較、Kernel Datapathは既存の採用保留 |
| RADIUS | `src/radius` が前景子の起動・停止と結果集計を担当。FreeRADIUS 3.2.11＋限定改修をPhase 0の仮採用 | [OCSPパッチ](../../scripts/step07c/freeradius-3.2.11-ocsp-staple.patch)と[保護成功順序パッチ](../../scripts/step07c/freeradius-3.2.11-protected-success.patch)。[post-auth設定](../../config/step10/radius-admission-post-auth.conf.example)で独立認可とNAS期限を供給。FreeRADIUS 4開発版は比較証跡 |
| 共通 | `src/common`。設定・操作入力、IPC、子管理、構造化ログ。専用OpenSSL 3.5.10にOSSをリンク | EAP-TLS／RFC 9190、TLS 1.3、TLS_AES_128_GCM_SHA256、ECDSA・ECDHE P-256、SHA-256・HKDF-SHA256、相互X.509を維持。TLS 1.2は既承認の比較・切分け位置付けを維持 |
| 仮想基盤 | QEMU 10.2.1、KVM、qcow2、独立3リンク、仮想シリアル・QMP・filter-dump | 専用ゲストと作業コピーで検証。ホストの既存ネットワークと標準OpenSSLの変更を伴わない構成 |

版・署名・取得物と実行バイナリのハッシュは[STEP 07-B実行記録](level0_step07_environment_build.md)・[依存台帳](level0_step07b_dependency_manifest.tsv)、限定改修は[STEP 07-C](level0_step07c_radius_feasibility.md)・[STEP 10](level0_step10_admission_integration.md)を参照。ここでの採用状態は当時の仮検証範囲。

## 操作・環境再現

1. [STEP 07-A手順](level0_step07_environment_build.md)で署名済みイメージを照合して `lab.py prepare`、既存の停止済み環境を使う場合は `lab.py restore` で別の作業コピーを作る。保存先をGit除外し、専用ソケットと旧証跡を保護する。`lab.py start` 後に4VMのKVM、3本の配線、シリアル、隔離、前後の時刻を確認する。
2. [ビルド仕様](level0_build_specification.md)とSTEP 07-B/Cの実行記録に従い、固定版の署名・SHA-256を照合して読取り専用ISOで搬入する。専用OpenSSLと採用パッチを使い、各ゲストでビルド・実リンク先・設定を照合する。試験CA・別々の端末鍵・有効なCRL/OCSP・RADIUS共有秘密をローカルで用意する。製品アプリは固定済み `HOSTAP_SRC` とlibmnl/libnftnlを設定して `make all test` で構築する。
3. [設定テンプレート](../../config/step10)を各ロールに展開し、パス、アクセス権、NIC、ロール固有のIPと証明書を照合する。RADIUS Controllerは `start`、`status`、`result` で専用UDP待受と集計を確認する。Switchは `status` で初期閉鎖とリース0を読み戻した後、専用Bridgeへポートを接続する。`close` は全閉鎖、`resync` は閉鎖から再同期する。
4. A/Bは `status` でidleを確認し、各々 `start` を操作する。`success`、Switchの認可と転送適用を確認して `send`、`result` で双方向の実受信を見る。端末の `stop` はLOGOFF。閉鎖確認後にアクセスポートを外し、端末、Switch、RADIUSを `quit` で終了する。RADIUSは `stop` 後に待受の消失を確認する。hostapd・wpa_supplicantの専用子はゲスト側で回収する。[製品構成の起動・終了手順](level0_step10_final_acceptance.md)
5. 新規試行IDで[STEP 11復旧](level0_step11_integration.md)と[連続送信](level0_step11_continuity.md)の再実行手順を使う。端末、RADIUS/NAS、フェンス、nftables読戻し、3リンクpcapを照合する。機密証跡はローカルに保存する。構成を片付けた後の保存・復元はSTEP 07-Aの手順を用いる。

## 要求・試験・判定

以下の「確認」は記載したPhase 0条件での結果。試験ID全体の判定と各保留ケースは[STEP 06試験仕様](level0_step06_test_specification.md)・[STEP 11全件対応表](level0_step11_integration.md)を参照。

| 要求と試験ID | 主な実測と評価 | 未達・未実施・判定不能 |
|---|---|---|
| CON-01〜05、SEC-04 · CONFIG-01、NET-01〜03 | 4VM KVM・シリアル、3リンク、キャプチャ、保存復元、ホストネットワークの前後比較を確認 | 最終構成の一括manifest、障害後の製品構成復元、長時間ドリフト。直近統合3試行のVM間差上限は約1.38秒 |
| FUNC-01・02、SEC-01・03、ACC-01 · TLS-01〜04、06〜08、L0-T01〜03 | 正規A/Bの独立EAP-TLS、TLS 1.3の版・suite・group、保護成功と空応答、不正CA・名前・期限・失効・TLS版不一致・staple異常の拒否を確認。内部EMSKの存在と除去を観測 | RFC 9190残件、暗号化された署名方式の独立取得、有線NASと端末のEAP Session-Id照合、各異常での製品転送同時観測 |
| FUNC-03・04、SEC-01、SYS-001・002のPhase 0部分、ACC-02・03 · TLS-05、SW-01、SW-07、L0-T04〜06・11 | 未登録有効証明書を認証診断で拒否。製品構成で独立認可denyの遮断、片側認可の遮断、双方現行認可時の双方向転送を確認。STEP 09でARP、IPv6、タグ付き等の迂回試験を実測 | 同一製品試行での未登録認証と転送、迂回入力の全反復。SYS-001／002のMACsec部分、ACC-02／03全体は後続 |
| SEC-03、ABN-04、ACC-04 · TLS-04・07 | 失効・CRL欠落／期限切れ・OCSP異常を認証段階で拒否 | 中間CAを含む全対象、配布・期限監視・成立済みセッションへの失効反映 |
| FUNC-07、SEC-06、ABN-05〜07、ACC-05 · SW-02・03・06、L0-T08・10 | 停止中の新規接続はunknownで閉鎖。復旧後は明示再認証の後だけ再開。300秒設定の成立済み試行はRADIUS停止後約268秒継続し、先行Access-Acceptから296.483／296.487秒が最後の対向到達。Controller強制停止は2.885〜2.967秒が最後の到達区間 | 300秒試行は認証開始に診断クライアントを使用。3アプリでの同条件反復、全異常・復旧、候補3秒への一般化は保留 |
| FUNC-04・06、L0-T07・09・10 · SW-04・08、NET-02、UNIT-01・02 | LOGOFF閉鎖、旧状態の単体拒否、QMPでcarrier 0→1と復帰後転送なしを確認 | 実Unix stream断・監視喪失時の製品遮断、実Netlink遅着時の独立閉鎖、要求IDと世代契約 |
| FUNC-06・07、SEC-04・05、ACC-06・07、NFR-01〜04 · UNIT-03、CONFIG-01、E1〜E4 | Cアプリのビルド・単体試験、製品3種同時稼働、診断ラベル・試験パケット・ルールを一部相関 | 全障害単体ケース、権限・ログ欠測・認証単位の一貫相関。時刻差のため短時間のVM間遅延は判定不能。保護通信込みのNFRは未実施 |
| FUNC-05・08、SEC-02・07、SYS-003以降 · MKA・MACsec・拡張EAP・Attestationの試験 | Phase 0構成と後続拡張の境界を設計済み | 後続Phaseの機能・実機試験は未実施 |

主要証跡は[認証](level0_step08_eap_tls_demonstration.md)、[転送](level0_step09_datapath_poc.md)、[製品アプリ](level0_step10_final_acceptance.md)、[停止・期限・リンク実測](level0_step11_continuity.md)。試験IDの照合にはこれらに記載したローカル試行JSONと三つのpcapを使用する。

## 残存リスクとPhase 1への影響

RFC教材の旧Level 1はEAP由来MKAとLinux Switch上のKaYを想定する。radius-labの承認済みPhase 1ではA/B間の事前共通CAK/CKNを用い、MKAを端末側で終端する。現行の移行判断はradius-labのロードマップと要求改訂に従う。 [旧段階別計画](https://github.com/ririmon22/RFC/blob/main/implementation/RADIUS%E5%AE%9F%E9%A8%93_%E6%AE%B5%E9%9A%8E%E5%88%A5%E9%96%8B%E7%99%BA%E8%A8%88%E7%94%BB%E3%81%A8%E3%82%B7%E3%83%BC%E3%82%B1%E3%83%B3%E3%82%B9.md) · [現行ロードマップ](../../ROADMAP.md)

| リスク | Phase 1以降への影響と確認条件 |
|---|---|
| 仮想stream断でSwitch carrierが維持される、Netlink応答不明時の独立閉鎖が未実装 | 既存アクセス許可と後続MKA通信の扱いを分離して設計する。実stream再接続・遅着で旧許可が再適用されないことを閉鎖読戻しと連続送信で確認する |
| 限定改修、RFC 9190と失効情報運用 | 試験CA直下のリーフ限定。最終採用の判断にはパッチ安全性レビュー、失効更新と欠測・期限切れ運用が必要。Phase 3以降のEAP方式拡張は別のプロトコル評価を行う |
| 監督・ログ相関・時計条件が未達 | MKA参加・SA・通信の事象を認証世代と取り違える可能性。A/B・Switch・RADIUSの観測経路と同一時計の測定をPhase 1設計の入力にする |
| MKAフレーム配送と端末のカーネル機能、OVS・市販機の共存が未確認 | Phase 1ではA/B独立EAPセッションを維持し、共通の事前設定CAK/CKNを別管理。既存の認証用EAPOL分離とMKA用EAPOL共存をレビューする。MACsecはPhase 2、製品機能はPhase 6で検証 |

**Phase 1移行条件**は、(1) Phase 0の完了承認と残件・残存リスクの扱いをユーザーレビューで記録する、(2) 未達を引き継げる範囲と移行前に解消する項目を確定する、(3) [MKA-01の試験計画](e2e_verification_plan.md)と実施条件をレビューし、Phase 1着手の明示承認を得ること。現評価時点で移行は保留。

Level 3のレビュー確認事項は、RADIUS停止とController停止で閉鎖の根拠がどう異なるか、認証EAPOLを分離したままMKA用EAPOLを中継するには何を検証するか。回答と評価結果はレビュー後に記録する。

## STEP別成果の索引

| STEP | 参照成果物 |
|---|---|
| 01〜02 | [homelab現状](level0_step01_homelab.md) · [QEMU・仮想ネットワーク](level0_step02_network_design.md) |
| 03 | [OSS比較](level0_step03_oss_selection.md) · [認証OSS](level0_step03_authentication_oss.md) · [TLS 1.3](level0_step03_tls13_profile.md) |
| 04〜06 | [システム基本設計](level0_step04_system_design.md) · [ソフトウェア基本設計](level0_step05_software_design.md) · [詳細設計](level0_step06_detailed_design.md) · [試験仕様](level0_step06_test_specification.md) · [ビルド仕様](level0_build_specification.md) |
| 07 | [環境構築・証跡](level0_step07_environment_build.md) · [依存台帳](level0_step07b_dependency_manifest.tsv) · [RADIUS実現性](level0_step07c_radius_feasibility.md) |
| 08〜09 | [EAP-TLS実証](level0_step08_eap_tls_demonstration.md) · [データパスPoC](level0_step09_datapath_poc.md) |
| 10〜11 | [製品実装と検証](level0_step10_final_acceptance.md) · [認証・認可・期限連携](level0_step10_admission_integration.md) · [統合検証](level0_step11_integration.md) · [継続・遮断実測](level0_step11_continuity.md) |
