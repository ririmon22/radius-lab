# Level 0 STEP 02 — QEMU・仮想ネットワーク設計

状態：レビュー案。STEP 01の調査結果は承認済み。構築、外部配布物のダウンロード、VM起動、ネットワーク設定、試験は未実施。

目的は、IEEE 802.1X・RADIUS・EAP-TLSによる端末認証と、Switchでの一般通信の双方向許可・遮断を、既存ホストネットワークから隔離して観測できる構成を設計すること。Level 0の平文試験はSYS-001・002の身元確認・認可・転送制御に関する部分検証として扱う。MACsecについては将来のL2搬送要件と確認計画を記載する。関連はCON-01・02・05、OPEN-06、L0-T04〜07・11。 [STEP 01調査結果](level0_step01_homelab.md) · [開発指示書](level0_codex_plan.md) · [システム要求仕様](../02_system_requirements/requirements.md)

## 1. 構成と設定候補

```mermaid
flowchart LR
    subgraph H["homelab / QEMU・KVM"]
        A["Supplicant A"]
        B["Supplicant B"]
        S["Linux Switch\nhostapd / Bridge / nftables"]
        R["FreeRADIUS"]
        C["ホスト操作端末"]
        A ---|"A–S · EAPOL / 試験L2"| S
        B ---|"B–S · EAPOL / 試験L2"| S
        S ---|"S–R · RADIUS専用L2"| R
        C -. 仮想シリアル .- A
        C -. 仮想シリアル .- B
        C -. 仮想シリアル .- S
        C -. 仮想シリアル .- R
    end
```

| VM | OS候補 | vCPU / RAM / 仮想ディスク上限案 | NIC名候補 / MAC / IPv4候補 |
|---|---|---|---|
| A | AlmaLinux 8系 x86_64 | 1 / 1536 MiB / 20 GiB | access0 / `02:52:00:00:01:01` / `198.18.10.11/24` |
| B | AlmaLinux 8系 x86_64 | 1 / 1536 MiB / 20 GiB | access0 / `02:52:00:00:02:01` / `198.18.10.12/24` |
| Switch | Ubuntu Server 24.04 x86_64 | 2 / 2048 MiB / 24 GiB | lan-a / `02:52:00:00:01:02` / IPなし、lan-b / `02:52:00:00:02:02` / IPなし、radius0 / `02:52:00:00:03:01` / `198.18.20.1/30` |
| RADIUS | Ubuntu Server 22.04 x86_64 | 1 / 2048 MiB / 24 GiB | radius0 / `02:52:00:00:03:02` / `198.18.20.2/30` |

5 vCPU・7 GiBを初期値にする。STEP 01の利用可能メモリ11 GiBを基準にホスト側の余裕を残し、4台同時起動時の実使用メモリ、スワップ、ディスク増分を測る。ディスクは同時に最大88 GiBのゲスト論理容量を見込む。ベース・保存世代・pcapは別途計上する。OSは開発指示書の候補を踏襲し、配布イメージと依存パッケージの組み合わせをSTEP 03で確認する。NICは `virtio-net-pci` を第一候補とし、起動ごとに構成が変わらないよう明示MACとデバイスIDを指定する。ゲスト名はMACに対応づけ、ドライバ認識と名前を実測で照合する。IPは隔離ラボ内の試験用候補で、構築前にホストの全経路・VPNの配布経路と照合する。 [STEP 01の資源調査](level0_step01_homelab.md) · [QEMU 10.2.1起動オプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx) · [IANA IPv4特別用途アドレス登録簿](https://www.iana.org/assignments/iana-ipv4-special-registry/iana-ipv4-special-registry.xhtml)

試験プロファイルでは全VMにデフォルト経路、DHCP、NAT、外部DNS、ブリッジの物理アップリンクを設けない。Switchゲストの `br-lab` はA/Bの2ポートだけを収容し、IPv4・IPv6のアドレスを持たせない。SwitchのIP転送を無効とし、S–RのNICはブリッジ外に置く。RADIUSは専用アドレスで待ち受ける候補とし、A/Bの管理はシリアルに集約する。A–B間の経路がSwitch内の転送制御を経由するため、CON-05とL0-T11の確認がしやすい。 [Linux Bridgeの公式資料](https://docs.kernel.org/networking/bridge.html) · [nftables Bridge filtering](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering)

## 2. リンク方式と転送制御

### 第一候補 — Unixソケットのstreamバックエンド

Switch側が `as.sock`、`bs.sock`、`sr.sock` の3つを待ち受け、A・B・RADIUSが各1本へ接続する。ソケットは短い絶対パスを持つホスト上の所有者専用ディレクトリに置く。起動時にSwitchの各リスナーを確認し、接続イベントとゲストNIC状態を確認する。既存ホストNIC、TAP、ブリッジを経由せず、3本の配線をプロセス引数でレビューできる。固定版ソースではstream上にパケット長とデータを運び、対向のnetdevへ渡す。そのためEtherTypeに依存しない搬送を期待できる。virtioの受信フィルタ、対象OSのドライバ、実際のフレーム配送は実測する。 [QEMU 10.2.1起動オプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx#L3289) · [stream実装](https://github.com/qemu/qemu/blob/v10.2.1/net/stream.c) · [パケット搬送実装](https://github.com/qemu/qemu/blob/v10.2.1/net/stream_data.c)

以下はA–Sの設定断片。B–SとS–Rも個別のID、MAC、パスを割り当てる。各VMの完全な起動設定は構築時に確定する。

```text
# Switch側
-netdev stream,id=as,server=on,addr.type=unix,addr.path=/tmp/rlab-RUN/as.sock
-device virtio-net-pci,id=lanA,netdev=as,mac=02:52:00:00:01:02
-object filter-dump,id=capAS,netdev=as,file=/tmp/rlab-RUN/as.pcap,maxlen=4096

# A側
-netdev stream,id=access,server=off,addr.type=unix,addr.path=/tmp/rlab-RUN/as.sock,reconnect-ms=1000
-device virtio-net-pci,id=accessA,netdev=access,mac=02:52:00:00:01:01
```

`reconnect-ms=1000` はクライアント側の再試行間隔の候補。認証にかける時間や、切断を検知してから転送を閉じるまでの許容時間はSTEP 04・06で決める。ソケットの再接続で転送許可を復元せず、新しい認証とSwitchの適用を待つ。 [NetdevStreamOptionsと接続イベント](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json)

### 代替候補 — TAP＋Linux Bridge

A–S、B–S、S–Rごとに専用のホストブリッジ1個とTAP2個を用意する。ホスト上のブリッジにはIPv4・IPv6のアドレスとアップリンクを設けず、既存の `virbr-auth`、`virbr0`、物理NIC、Tailscaleには接続しない。QEMU側の候補は `-netdev tap,id=as,ifname=<専用TAP>,script=no,downscript=no,vhost=off`。ホストのTAPやブリッジで直接観測できるため、第一候補で配送・切断・観測の要件を満たせない場合に評価する。

TUNデバイスへのアクセスとTAP・ブリッジを構成する権限は別途確認する。ホスト側の透過ブリッジは予約リンクローカル宛先のEAPOL（`01:80:c2:00:00:03`）を既定設定で転送しない可能性がある。A–SとB–Sの専用ブリッジに限り、採用カーネルでビット3（`0x8`）のforward maskが設定可能かを確認し、設定値と両端のpcapで立証する。Switchゲスト内ではEAPOLをポート間転送するためのmask変更を行わず、hostapdのポート受信を確認する。代替案の比較に進む場合は追加デバイスと権限、作成前後の確認、撤去対象を先に提示する。 [Linux TUN/TAP](https://docs.kernel.org/networking/tuntap.html) · [Linux Bridgeの受信処理](https://github.com/torvalds/linux/blob/v6.8/net/bridge/br_input.c) · [Bridge設定の検証処理](https://github.com/torvalds/linux/blob/v6.8/net/bridge/br_sysfs_br.c)

### Switchゲストの転送

`bridge` ファミリーの `forward` フックを既定dropとし、送信元と転送先のアクセスポート双方に有効な許可がある場合に限り一般通信を通す。転送拒否をポート開通前に適用する。Switch自身の処理に入る経路と外へ出る経路も観測し、認証に必要なEAPOLは各アクセスNICでローカル受信し、S–RでのみRADIUSを交換する。bridgeの転送カウンタに加えて実送信・対向受信を照合する。hostapdの有線ドライバ、ポートごとの状態通知、nftablesの更新API、失敗・切断時の無効化はSTEP 03〜06で詰める。 [hostap公式資料](https://w1.fi/) · [nftables Bridge filtering](https://wiki.nftables.org/wiki-nftables/index.php/Bridge_filtering)

## 3. 起動、運用、取得と復元

| 項目 | 選定案と理由 | 根拠 |
|---|---|---|
| KVM | QEMU 10.2.1と `-machine q35,accel=kvm -cpu host` を候補にし、KVMを明示して起動失敗を観測可能にする。同一homelabでの再現を前提とし、実際のmachine typeとCPU情報を記録する。 | [QEMU 10.2.1起動オプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx) · [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html) |
| 仮想シリアル・QMP | 各VMに `-chardev socket,id=con,path=<VM>.console,server=on,wait=off -serial chardev:con -display none -monitor none -qmp unix:<VM>.qmp,server=on,wait=off`。ゲストはカーネル引数 `console=ttyS0,115200n8` と `serial-getty@ttyS0.service` を候補とする。コンソールはゲスト操作、QMPはQEMU制御に用いる。リンク全断時にもゲストを操作できる構成にする。 | [QEMU chardev・serial・QMPオプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx) · [systemd-getty-generator](https://www.freedesktop.org/software/systemd/man/latest/systemd-getty-generator.html) |
| 取得・ビルド | 承認後、公式ISO、ソース、対応する署名・ハッシュ、ゲスト向け依存パッケージをホストの作業用領域に取得し、読み取り専用ISO等で各ゲストへ渡す案を優先。ビルドは各ゲストと同じOS世代で行い、版別の専用prefixへ配置する。ゲスト標準の依存ライブラリを優先し、専用OpenSSLが必要な場合はprefixを分け、実行時のリンク先を確認する。オフラインで依存を解決できない場合は、試験リンクのない使い捨てビルドVMに限って、一時的な取得用ネットワークを別途審議する。 | [AlmaLinux配布元](https://almalinux.org/get-almalinux/) · [Ubuntuパッケージ管理](https://documentation.ubuntu.com/server/how-to/software/package-management/) · [hostap](https://w1.fi/) · [FreeRADIUS](https://www.freeradius.org/releases/) · [OpenSSL](https://openssl-library.org/source/) |
| 保存・復元 | 読み取り専用のqcow2ベースをOS世代ごとに保存し、VM別・試行別の書き込み用overlayを作る。A/Bのベースは共用し、hostname、machine-id、IP、資格情報は各VMで分離する。保存・復元は全VM停止後に行う。正常終了後にベースとoverlayの組を保存するか、単独qcow2へ変換する。復元時は新しい作業コピーを作り、`qemu-img info --backing-chain` とハッシュで元を照合する。VMのメモリや実行中の認証セッションを復元する方式は初期案から外し、起動後に遮断・時刻・再認証を確認する。 | [QEMU 10.2.1 qemu-imgの仕様](https://github.com/qemu/qemu/blob/v10.2.1/docs/tools/qemu-img.rst) |
| VM間時刻同期 | `-rtc base=utc,clock=host` を全VMで明示し、起動時の共通基準にする。RTC設定だけで稼働中のゲスト時計の同期を保証しない。ホストの同期状態を読み取りで確認し、起動・復元後と試験前後に各ゲストのUTCをホストと比較する。ずれが許容値を超える場合は、専用virtio-serial経由のQEMU Guest Agent `guest-set-time` を第二候補とし、試験開始前にホストUTC参照値を設定する。試験中の時刻変更は記録し、区間時間には単調時計を使う。 | [QEMU RTC設定](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx#L4669) · [Guest Agentの時刻設定API](https://github.com/qemu/qemu/blob/v10.2.1/qga/qapi-schema.json#L135) |
| 実行権限 | 設計と静的な確認は通常サンドボックスで行う。KVM試験は必要なコマンドのみ承認を経てサンドボックス外で現ユーザーとして実行する。通常サンドボックスにはKVM/TUNが見えず、ホストではKVM API 12を確認済み。承認やデバイスアクセスが得られなければKVM試験は保留する。TCGは承認された場合の診断候補で、KVMの判定や性能測定には使わない。 | [STEP 01の権限調査](level0_step01_homelab.md) · [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html) |

ディレクトリを試行別に分け、ソケット、イメージ、証跡の親ディレクトリは所有者専用、実行時umaskは `077` を候補とする。VMの起動・正常停止を追跡し、停止後は該当試行のプロセス・ソケットだけを確認して片づける。代替案では専用TAP・ブリッジも作成時の一覧と照合して撤去する。ハッシュ・構成・匿名化した結果を記録し、秘密鍵、共有秘密、資格情報入りイメージ、生pcapはGitに登録しない。

## 4. 実現性確認計画

すべて未実施。STEP 07は構築後の基盤確認、STEP 08はEAP-TLS、STEP 09は転送制御を担当する。試行ID、起動オプション、ホスト・ゲストの版、実測値、観測点と証跡参照を記録する。

| ID / 工程 | 方法と判定条件 |
|---|---|
| NET-01 / 07 · KVM | まず1台、次に4台をKVM指定で起動し、コンソールのゲスト起動完了、各QEMUプロセスの `/dev/kvm` 使用または対応するQMP照会結果、メモリ・スワップを記録する。4台が同時に操作可能で、KVM指定でエラーがないことを確認する。 |
| NET-02 / 07・08 · EAPOL | A/Bそれぞれの実際のEAPOLを送信側とSwitch側で採取する。EtherType `0x888e` とPAE宛先、hostapdのポート受信、EAP応答を突き合わせ、反対側アクセスリンクにそのフレームが出ないことを確認する。STEP 08ではRADIUSログと照合し認証成功・失敗を確認する。 |
| NET-03 / 07 · 将来のMACsec搬送 | 合意された場合、隔離リンクに試験用の識別子を持つ `0x88e5` の合成L2フレームを送り、両方向のEtherType・長さ・データを送受両端で照合する。通常MTUと将来のMACsecオーバーヘッドを含む想定サイズで確認する。構文上有効なMACsec、MKA、SA、暗号化と復号の成立は将来の承認済み段階で確認する。 [Linux EtherType定義](https://github.com/torvalds/linux/blob/v6.8/include/uapi/linux/if_ether.h) |
| NET-04 / 07 · pcap | Switch側の3つのnetdevに `filter-dump` を1個ずつ付ける。異なるファイル名で、双方向の既知フレームをlibpcapとして読み取れ、採取長と元の長さを判別できることを確認する。正の対照にゲスト側pcapを使い、書き込みエラーも点検する。同一VM内で3リンクを観測して時計の基準を揃える。 [固定版のdump実装](https://github.com/qemu/qemu/blob/v10.2.1/net/dump.c) |
| NET-05 / 07・09 · 切断・再接続 | ① Switch側の対象NICをQMP `set_link` でdown/upし、ゲストのcarrierと対象ポートの通信停止・復帰を観測する。② A/Bの一方を停止・再起動して実ソケットを切断し、Switch側のSTREAM切断・接続イベント、carrier、相手リンクの継続を観測する。必要に応じてSwitch再起動でクライアント自動再接続も確認する。TAP案ではTAP側の切断とゲストcarrierを別々に測る。QMP応答やソケット状態だけでcarrierを判定しない。実ソケット切断がSwitchゲストのcarrierに反映されない場合は、認可を閉じる別の検知手段をSTEP 04で審議し、要件を満たせなければTAP案と比較する。STEP 09では転送許可の解除と再認証前の遮断を実送受信・カウンタで確認する。 [QMPのset_linkとstreamイベント](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json) |
| NET-06 / 07 · シリアル | 各VMで起動ログを確認し、リンク全断の状態でシリアルログイン、コマンド入力、正常停止ができることを確認する。コンソールから切断・再接続して操作を再開できることも観測する。 |
| NET-07 / 03・07 · 取得とビルド | STEP 03で上流ソース、配布版、署名・ハッシュ、依存、手順と必要な公開APIを特定する。STEP 07で取得物を照合し、外部NICのないゲストで渡したメディアからビルドし、バイナリの版・依存解決・起動を確認する。 |
| NET-08 / 07 · 復元 | 全VM正常停止後、ベースのハッシュ、overlayチェーン、ディスク配置を記録する。別の作業コピーへ復元し、各VMの起動、ID・NIC・IPの一致、ベースの非変更、初期遮断を確認する。 |
| NET-09 / 07・11 · 時刻 | ホストから各ゲストの測定を前後で挟み、往復時間とオフセットの推定範囲を記録する。起動直後、4台稼働中、復元後、試験前後を比較する。暫定目標はホストおよび各VM間の差が100 ms以内で、測定の不確かさを含めて評価する。詳細試験の要求精度はSTEP 06で決める。 |
| NET-10 / 07・09 · 隔離と遮断 | VMのNIC・経路、Switchのbridge所属、ホスト構成を前後で確認する。A/Bとも未認証、片側のみ認証、両側認証の各状態で送信側・対向側のpcap、Switchの実ルールとカウンタ、RADIUSログを照合する。IPv4・IPv6・ARP・ブロードキャスト・未知宛先と管理経路への迂回を確認する。 |

`filter-dump` の時刻は固定版ソース上、初期化時のRTC由来の基準値とQEMUの仮想クロックから算出される。VM停止・再起動をまたぐpcapやゲストのUTCログは、時刻だけで順序を判定しない。試験ID、リンク、送受信方向、フレーム識別子、認証イベントを照合し、必要な場合は同時採取したゲストpcapで時刻差を見積もる。 [QEMU 10.2.1 net/dump.c](https://github.com/qemu/qemu/blob/v10.2.1/net/dump.c#L60)

## 5. 未確定事項と承認

| 論点 | 関連 | 決める工程 |
|---|---|---|
| Unixソケットを第一候補とする構成、シリアルのみの運用、IP候補と資源初期値、保存場所 | CON-02・05、OPEN-06 | STEP 02の設計レビュー。IP重複・資源はSTEP 07で確認 |
| ゲストの小版と配布媒体、OSS版・IPC・TLS互換性、オフライン依存解決と取得権限 | FUNC-02・04、SEC-04 | STEP 03で選定、STEP 07の実行前に取得範囲を承認 |
| 切断検知、許可解除・再認証の契機、転送制御と管理経路の詳細、pcap保存期間、時刻精度 | SYS-002、CON-05、OPEN-04〜06、L0-T07・10・11 | STEP 04〜06で確定し、STEP 07〜11で確認 |
| TAP代替へ切り替える条件と追加権限 | CON-05、OPEN-06 | 第一候補で必要な機能が満たせない場合に、影響を提示して別途承認 |
| 将来のMACsec搬送確認の位置づけと試験フレームの最大長 | SEC-02、CON-02、OPEN-06 | STEP 06で合成フレーム試験の採否を決め、実MACsec試験は該当レベルで承認 |

Level 3のレビュー質問候補は、Unixソケット方式の隔離理由とTAP方式でPAE宛先を追加確認する理由、ソケット接続・ゲストcarrier・転送許可を独立して観測する理由。回答・評価・補足はレビュー後に記録する。

設計承認後は開発指示書に従い、STEP 03〜06でOSS・設計・試験条件を確定した上で、STEP 07の承認を得て環境構築を開始する。本文書の設定候補はホストやゲストに適用していない。

## STEP 07-A実測を受けた未決事項

- **NET-05／L0-T07・09** — QEMU streamの実切断でSwitchのcarrierが1のまま維持され、QMPの `NETDEV_STREAM_DISCONNECTED`／`NETDEV_STREAM_CONNECTED` と通信断・復帰を観測した。仮想環境用ホスト監視アダプターがQMPとnetdev IDを論理ポートに対応付け、共通イベントとしてSwitchへ渡す案を第一候補とする。実機用アダプターはrtnetlinkのリンク通知と初期状態照会を担当する。QMPソケットはホスト側に置き、認証・認可・転送の各モジュールでは共通のポート状態と世代だけを使用する。再接続は認証開始可能の通知候補とし、既存許可の復活条件から外す。起動時の整合確認、イベント欠落／監視断時の閉鎖、制御経路、実機との通知意味の差はSTEP 09で検証しレビューする。 [07-A実測](level0_step07_environment_build.md) · [QEMU 10.2.1 QAPI](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json)
- **NET-01／L0-T11** — 起動と復元直後に暫定100 ms超を観測。試験前後と長時間試行の途中で、4VMのUTC／対ホストオフセット区間、VM間差の上限、ホスト同期状態、補正有無を記録する。アプリ内の期限は単調時計、ゲスト間ログと証明書検証はUTCを使う。長時間ドリフト、継続同期方法、測定不確かさと許容差は後続試験で検証しレビューする。 [試験仕様](level0_step06_test_specification.md) · [07-A実測](level0_step07_environment_build.md)
