# Level 0 STEP 01 — homelab実行環境調査

調査日：2026-12-02（JST）。目的は、IEEE 802.1X・RADIUS・EAP-TLSのQEMU仮検証に向けて、既存ホストの資源、実行権限、ネットワークと設計候補を確認すること。

## 実測結果

| 項目 | 確認結果 |
|---|---|
| OS・CPU | Ubuntu 26.04.1 LTS、Linux `7.0.0-42-generic`、x86-64。Core i7-8550U、4コア・8論理CPU、VT-xあり |
| メモリ・ディスク | RAM 15 GiB、調査時の利用可能容量11 GiB、スワップ4 GiB。作業領域のファイルシステムに660 GiBの空き |
| QEMU・KVM | QEMUとqemu-imgは10.2.1（`1:10.2.1+ds-1ubuntu3.3`）。ホスト上の現ユーザーで `/dev/kvm` を開き、`KVM_GET_API_VERSION` の戻り値12を確認。VM起動は未試験 |
| TUN/TAP・権限 | ホストの `/dev/net/tun` は現ユーザーで読み書き可能。TAP作成、ブリッジ接続の権限と実動作は未確認。通常のCodexサンドボックスではKVM/TUNデバイスが見えず、netlink照会も拒否された |
| 既存ネットワーク | IPv4・IPv6のデフォルト経路は `wlo1`。`eno1`、`virbr-auth`、`virbr0` はDOWN。`tailscale0` あり。照会時にブリッジ配下のポートは表示されなかった |
| ホスト上のツール | ip、bridge、nft、tc、tcpdump、virsh、Cビルドツールあり。wpa_supplicant 2.11、OpenSSL 3.5.5。hostapdとFreeRADIUSのホスト用パッケージは未導入 |

ホスト側の確認にはサンドボックス外の読み取り専用診断を使用した。パッケージ導入、ネットワーク設定変更、VM起動、ソース実装、認証・転送試験は未実施。

## 既存要求との対応

- RFCリポジトリのLevel 0は市販802.1Xスイッチを想定し、本リポジトリのQEMU仮検証ではLinux Switch VMを代替とする。
- SYS-001・002は両リンクのMACsec保護を一般通信の条件とする。L0-T06の平文通信は身元確認・認可・転送制御の部分検証として記録し、SYS-001・002全体の合否はMACsecを含む段階で評価する。
- 不正な証明書による認証失敗と、有効な証明書を持つ端末へのポリシー拒否には別の判定根拠がある。後者をLevel 0で明示的に試験するかはSEC-01・ABN-02と対応づけて開発STEP 04で整理し、試験条件はSTEP 06で確定する。

## 開発STEP 02の設計候補

| 候補 | 根拠と制約 |
|---|---|
| 第一候補：KVM＋QEMUのUnixソケットL2リンク | A–Switch、B–Switch、Switch–RADIUSを独立したポイントツーポイントリンクとする。既存ホストブリッジやTAPへの接続を避けられる。A/Bは仮想シリアルで管理し、試験中はA/Bに管理NICを設けない。QEMU 10.2.1で `stream` バックエンドの存在を確認済み。EAPOL配送、ソケット切断時のゲストNIC状態、pcap採取は後続試験で確認する |
| 代替：KVM＋専用TAP／ホストブリッジ | 3リンクをそれぞれ専用のL2セグメントにでき、ホストでリンク別に観測しやすい。TAP・ブリッジの作成権限、既存ネットワークとの隔離、追加構成だけを撤去する手順が必要。第一候補で必要なリンク断試験や観測を行えない場合に比較する |

Switch VMではLinux Bridgeとnftablesの `bridge` ファミリーを候補とする。A/B間の一般通信は初期状態で双方向とも拒否し、両ポートの許可が適用された場合に転送する。hostapdの認証結果、EAPOLのローカル受信、ARP・IPv6・ブロードキャスト等の遮断、Switchの実ルールとカウンタを後続試験で照合する。

初期資源案はA/B各1 vCPU・1.5 GiB（AlmaLinux 8系）、Switch 2 vCPU・2 GiB（Ubuntu 24.04）、RADIUS 1 vCPU・2 GiB（Ubuntu 22.04）。合計5 vCPU・7 GiB。4台同時稼働時の負荷は未測定。

### 未決事項とレビュー

| 論点 | 関連 | 決める工程 |
|---|---|---|
| リンク方式、NIC、IP、経路、管理経路の分離、資源配分、実行権限、観測点、停止・復旧手順 | CON-02・05、OPEN-06 | 開発STEP 02 |
| 固定版OSSの有線認証・転送制御機能、公開API/IPC、ビルド依存関係 | FUNC-02・04・06 | 開発STEP 03 |
| 有効な証明書に対するポリシー拒否の試験範囲 | SEC-01、ABN-02 | 開発STEP 04・06 |

理解度レビュー（目標Level 3）の質問候補は、A/Bに共通の管理NICを設けた場合の迂回経路と、片側のみ認証済みの場合にSwitchの遮断を示すために必要な観測。回答・評価・補足はレビュー後に記録する。STEP 02への着手は設計の議論と明示承認を待つ。

## 参照資料

- [Level 0開発指示書](level0_codex_plan.md)
- [ロードマップ](../../ROADMAP.md)
- [要件定義](../01_requirements/requirements.md)
- [システム要求仕様](../02_system_requirements/requirements.md)
- [Attestation設計検討](../design_studies/attestation_timing.md)
- [RFCリポジトリの段階別開発計画](https://github.com/ririmon22/RFC/blob/d4a4a0b658ca5e126e8cc03f7be16632e4784a07/implementation/RADIUS実験_段階別開発計画とシーケンス.md)
- [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html)
- [QEMUの起動オプション](https://www.qemu.org/docs/master/system/invocation.html)
- [nftablesのブリッジフィルタリング](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering)
