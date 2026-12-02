# Level 0 STEP 07 — 環境構築記録

状態：承認済みSTEP 07-Aの計画と実行記録。STEP 07-Bと07-Cは別ゲートとする。 [STEP 02](level0_step02_network_design.md) · [ビルド仕様](level0_build_specification.md) · [試験仕様](level0_step06_test_specification.md)

## 1. STEP 07-Aで構築する範囲

homelab上の既存QEMU/KVMを現ユーザーで使い、次の4 VMを起動する。S–Rをアクセスリンクから分離する。Switchゲストはこの段階ではA/B間のブリッジやルーティングを構成せず、リンク搬送と隔離を検証する。 [STEP 02の構成](level0_step02_network_design.md) · [QEMU 10.2.1の起動オプション](https://github.com/qemu/qemu/blob/v10.2.1/qemu-options.hx)

| VM | イメージ候補 | vCPU／RAM／仮想ディスク上限 | 接続 |
|---|---|---|---|
| Supplicant A | AlmaLinux 8 Generic Cloud x86_64 | 1／1536 MiB／20 GiB | `as.sock` のクライアント |
| Supplicant B | 同じAlmaLinuxベース、別overlay・別instance-id | 1／1536 MiB／20 GiB | `bs.sock` のクライアント |
| Switch | Ubuntu 24.04 LTS Noble amd64リリース済みcloud image | 2／2048 MiB／24 GiB | `as.sock`、`bs.sock`、`sr.sock` のサーバー |
| RADIUS | Ubuntu 22.04 LTS Jammy amd64リリース済みcloud image | 1／2048 MiB／24 GiB | `sr.sock` のクライアント |

**初期化の第一候補は公式cloud image＋ローカルNoCloud媒体。** ゲストからの外部取得なしでノード名、instance-id、起動時のNIC設定、シリアルログインを統一できる。各VMのローカル操作はホスト側の所有者専用Unixソケットとゲストアカウントを使用する。ゲスト用の初期認証情報は必要な場合だけローカルに生成し、NoCloud媒体・ログ・認証情報は公開成果物に含めない。公式イメージの署名、ゲストに同梱されるcloud-initの設定対応、シリアルログインの成立を確認する。成立しない場合は、同じOS系列の署名検証済みオフラインインストーラを比較し、取得・設定手順の変更を提示する。 [AlmaLinux Generic Cloudと署名確認](https://wiki.almalinux.org/cloud/Generic-cloud.html) · [Ubuntu Noble](https://cloud-images.ubuntu.com/releases/noble/release/) · [Ubuntu Jammy](https://cloud-images.ubuntu.com/releases/jammy/release/) · [cloud-init NoCloud](https://docs.cloud-init.io/en/latest/reference/datasources/nocloud.html)

## 2. 承認を求める操作と権限

| 操作 | 必要な権限と対象 |
|---|---|
| イメージと署名資料の取得 | ホストから公式配布元へHTTPS。OSイメージ3種、チェックサム、署名と照合用の公式公開鍵に限定。取得したファイル名、リリース識別子、URL、アーキテクチャ、鍵指紋、署名検証結果、SHA-256を台帳化する。Ubuntuは署名付きSHA256SUMS、AlmaLinuxは公式手順に従う。検証不一致のものは起動しない。 |
| QEMU/KVMの実行 | 通常のCodexサンドボックスには `/dev/kvm` が見えない。必要なコマンドに限り、承認付きでサンドボックス外の**現ユーザー**として実行する。STEP 01では同ユーザーのホスト側KVM API応答値12を確認済み。 |
| ホスト上の書込み | ワークスペース内の専用ローカル保存領域にVMイメージ・overlay・NoCloud媒体・生証跡を保存する案。開始前にGit除外を検証してから書き込む。ソケット類は短いパスの所有者専用ランタイムディレクトリ、アクセス権0700とumask 077。 |
| ゲスト内の管理 | この試行専用のゲスト内で、名称、静的アドレス、シリアル、初期アクセス状態に限って管理権限を使う。時刻が合わない場合はホストの同期状態とゲスト時刻のずれを先に記録し、必要ならゲストのみ補正して再測定する。 |
| 停止・復元 | 専用の4プロセスと識別済みQMPソケットが対象。通常はゲストの正常停止、試行固有PIDの確認、停止済みoverlayの保存・復元を行う。強制停止が必要なら対象と影響を確認する。 |

ホストのネットワーク設定、標準OpenSSL、パッケージ、サービスを変更する権限は本計画に含まない。ホストsudo、TAP構成、既存ブリッジへの接続、NAT、ホスト向けポート公開、TCGへの切替は別の判断とする。必要なツールや権限が得られない場合、既存ツールで代替できる範囲を調べ、追加操作が必要な場合は理由と影響を提示する。 [STEP 01の権限調査](level0_step01_homelab.md) · [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html)

## 3. 実行順と合格条件

| 順序 | コマンド・目的の候補 | 確認結果として残す内容 |
|---|---|---|
| A1 事前確認 | `git status --short --branch`、QEMU版、資源、KVMアクセス、ホストのNIC・経路・ブリッジを読取り。試験IPと現行経路の重複を確認。 | ホスト構成の基準、権限、既存プロセスに影響がないこと。KVM確認はデバイスアクセスと実VM起動で区別。 |
| A2 配布物と保存領域 | `curl`、`gpgv`、`sha256sum`。配布元のリリース識別子を記録し、そのファイル名と署名付きチェックサムを対応させる。 | 署名とハッシュを照合した3種類のベース。取得・照合エラーと回復手順。 |
| A3 overlay・初期化媒体 | `qemu-img info` で形式を確認し、`qemu-img create -f qcow2 -F qcow2 -b <base> <overlay>` を形式確認後に使用。必要な場合は検証済み原本と変換後ベースを区別して記録。 `cloud-localds` とノード別NoCloud設定で4台を初期化。 | ベースのSHA-256、4個の別overlayとbacking chain、個体IDと構成。ベースは読取り専用扱い。 |
| A4 1台→4台起動 | `qemu-system-x86_64` をKVM明示、virtio NIC、`stream` 3本、VM別QMP／シリアル、Switchの3 NICに `filter-dump`。各VMでシリアルログインとコマンド実行、QMPで状態・加速器確認、リンク操作、正常停止を試す。 | QMP応答、実KVM利用、各VMのOS版、コンソール操作、4台同時起動時の資源。既存ユーザーとして起動。サーバー側のリスナー確認後に各クライアントを接続。 |
| A5 配線・隔離 | 必要に応じ各リンクの両端だけへ一時的なゲスト内アドレスを割り当て、識別可能な合成フレームで各リンクの双方向配送を試す。3つのpcapを `tcpdump -r` で照合。QMP `set_link` とソケット切断／再接続を別々に観測。 | 他リンク・ホスト側へ迂回しない。A↔Bの直接受信なし、試験用NIC以外なし、デフォルト経路・ブリッジ・ルーティングなし。QMPの成功応答とは別にゲストcarrierとフレームの停止・再開を記録。外部相手への試験通信は送らず、設定とラボ内観測で隔離を確認。一時アドレスは除去し、設計案のIP・初期隔離へ戻す。 |
| A6 時刻と復元 | ホストUTCでゲストの `date -u` を前後から挟み、各ゲストとの差と測定誤差を確認。正常停止→overlayの保存→別作業コピーから起動し、チェーン・VM個体・時刻を再照合。 | VM間・ホストとの差を実測。暫定基準は不確かさ込みで100 ms以内。基準外や測定精度不足はそのまま記録。復元後の同一ID・配線・隔離と、原本の非変更を確認。 |

VM 4台の設定合計は5 vCPU、7 GiB RAM。作業領域は現在660 GiB空き。88 GiBは4台分の仮想ディスク容量上限であり、実使用量はoverlayや保存世代ごとに測る。STEP 07-AはNET-01およびSTEP 02の基盤試験の範囲。hostapdを使った正式なEAPOL・認証・転送制御試験は後続のOSS構築後に行う。 [QEMU qemu-img](https://github.com/qemu/qemu/blob/v10.2.1/docs/tools/qemu-img.rst) · [QMPリンク操作](https://github.com/qemu/qemu/blob/v10.2.1/qapi/net.json) · [filter-dump実装](https://github.com/qemu/qemu/blob/v10.2.1/net/dump.c)

## 4. 成果物と記録方式

- 07-Aの構築後に、環境準備・QEMU起動・正常停止・復元スクリプト、ノード別設定テンプレート、配布物台帳、実行手順、試験報告を整理する。本書に実行ID、日時、対象VM、実行コマンド、目的、終了状態、観測結果、問題、解決方法、証跡参照を記録する。秘密の引数・データは記録から取り除く。
- 生pcap、VMイメージ、NoCloud媒体、認証情報、秘密鍵、共有秘密は専用ローカル領域。公開候補は再現に必要なスクリプト、秘密を含まない設定例・配布物台帳、匿名化した実測要約と証跡ハッシュ。実測前に合格を記載しない。
- 07-Bは指定OSSについて修正状況、採用版、署名、ハッシュ、ビルド設定・依存と手順を提示してから承認済み分を構築する。OSSビルドスクリプトはこの段階の成果物。
- 07-CはFreeRADIUS 4系の固定点を第一の隔離PoC候補とし、TLS 1.3、保護成功、stapling、CRL、MSK/EMSK、Session-Id、RADIUS属性、認可、ログ、hostapd相互運用を評価する。最終採用は保留。不成立ならhostapd内蔵RADIUSと3系限定改修を比較する。TLS 1.2へのフォールバックやRFC 9190要件の緩和を設けない。 [STEP 06の比較](level0_build_specification.md) · [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html)

## 5. 事前確認の記録

| 読み取り専用で実行したコマンド | 目的・結果・制約 |
|---|---|
| `git status --short --branch` | 調査開始時は `main...origin/main`、作業ツリー差分なし。本計画を追加した。 |
| `qemu-system-x86_64 --version`、`qemu-img --version` | 両方10.2.1（Ubuntuパッケージ `1:10.2.1+ds-1ubuntu3.3`）。起動は未試験。 |
| `command -v` | curl、gpg、gpgv、sha256sum、python3、xorriso、genisoimage、cloud-localds、tcpdumpを確認。socatは見つからず、Python標準ライブラリを使うUnixソケットクライアントを候補とする。 |
| `free -h`、`df -h .` | RAM 15 GiB、利用可能12 GiB、作業ファイルシステム空き660 GiB。 |
| `test -c /dev/kvm` | 通常サンドボックスではデバイスなし。STEP 01のホスト側KVM調査を根拠にA1で再確認する。 |

後続の実測と判定は6節以降。

## 6. 実行手順と配布物台帳

実行日：2026-12-02〜03 JST。承認済みの操作をhomelabで実行した。スクリプトは [scripts/step07a](../../scripts/step07a)、設定テンプレートは [config/step07a](../../config/step07a)。ホストで既存のPython 3.11以上、QEMU、qemu-img、curl、GnuPG、cloud-localds、OpenSSL CLI、tcpdump、iproute2を使う。専用保存領域 `.radius-lab-local/` はGit除外を確認済み。設定テンプレートのプレースホルダだけを追跡し、書き込んだNoCloud媒体やコンソール認証情報は同領域に保管する。

| 配布物 | SHA-256 | 配布元署名の記録 |
|---|---|---|
| AlmaLinux 8 Generic Cloud x86_64（2026-11-23版と同じダイジェスト） | `5c3f62b9649fd5649faaaa204c763d0ce671ba7a3012168f73a20df7a219d9c2` | AlmaLinux OS 8 #2 `BC5EDDCADF502C077F1582882AE81E8ACED7258B`、2026-11-23、検証成功。 [AlmaLinux公式鍵](https://almalinux.org/security/) |
| Ubuntu 24.04 Noble amd64 release 20261017 | `04e8f2461a16a44e78a370284471f29616cdd9baf1893df25807b71f985b6c94` | Ubuntu cloud image keyring `D2EB44626FDDC30B513D5BB71A5D6C4C7DB87C81`、2026-10-17、検証成功。 [公式配布](https://cloud-images.ubuntu.com/releases/noble/release/) |
| Ubuntu 22.04 Jammy amd64 release 20261109 | `77d19e53656f87c95f1f6c6be59c789083b3f77fa08f9d88011ee04085c61f87` | 同Ubuntu鍵、マニフェスト署名2026-11-14、検証成功。 [公式配布](https://cloud-images.ubuntu.com/releases/jammy/release/) |

取得URL、署名URL、サイズ、GnuPGステータスは各ローカル `verified.json` に保存。公式配布のURLが更新された場合、既存の検証済み集合を再利用するか、別集合に取得して署名とハッシュを新たに照合する。初回のAlmaLinux検証は鍵ファイルに旧鍵・現行鍵が併存し、単一旧鍵の想定と合わず停止した。公式資料で照合した現行鍵だけを検証用鍵束から選ぶように修正し、新しい取得ディレクトリで検証した。

### 再実行例

新規ディレクトリ名を選び、実行前に `git check-ignore` で保存先を確認する。QEMU、ホストネットワークの読取り、ホストの専用Unixソケット操作はサンドボックス外の現ユーザーで実施した。シリアルの疎通測定で使うsudoは各専用ゲストの中でだけ使用した。

```sh
umask 077
mkdir -p .radius-lab-local
mkdir .radius-lab-local/images-new .radius-lab-local/host-new
python3 scripts/step07a/host_network.py .radius-lab-local/host-new before
python3 scripts/step07a/fetch_images.py .radius-lab-local/images-new alma
python3 scripts/step07a/fetch_images.py .radius-lab-local/images-new noble
python3 scripts/step07a/fetch_images.py .radius-lab-local/images-new jammy
python3 scripts/step07a/lab.py prepare .radius-lab-local/run-new \
  .radius-lab-local/images-new/alma/verified.json \
  .radius-lab-local/images-new/noble/verified.json \
  .radius-lab-local/images-new/jammy/verified.json
python3 scripts/step07a/lab.py start .radius-lab-local/run-new
python3 scripts/step07a/verify.py .radius-lab-local/run-new .radius-lab-local/run-new/verification.json
python3 scripts/step07a/socket_cycle.py .radius-lab-local/run-new socket-cycle-01
python3 scripts/step07a/check_time.py .radius-lab-local/run-new .radius-lab-local/run-new/time-check.json --correct-guests
python3 scripts/step07a/host_network.py .radius-lab-local/host-new after
python3 scripts/step07a/lab.py stop .radius-lab-local/run-new
python3 scripts/step07a/capture_summary.py .radius-lab-local/run-new
python3 scripts/step07a/lab.py restore .radius-lab-local/run-new .radius-lab-local/restore-new
python3 scripts/step07a/lab.py start .radius-lab-local/restore-new
python3 scripts/step07a/verify.py .radius-lab-local/restore-new .radius-lab-local/restore-new/verification.json
python3 scripts/step07a/check_time.py .radius-lab-local/restore-new .radius-lab-local/restore-new/time-check.json --correct-guests
python3 scripts/step07a/lab.py stop .radius-lab-local/restore-new
```

手動接続は `python3 scripts/step07a/console.py .radius-lab-local/run-new switch`。対象は `switch`、`a`、`b`、`radius`。端末側の切離しはCtrl-]。自動測定と同時に同じシリアルへ接続しない。起動した実行引数はVM別 `qemu-command.json`、ゲストの操作命令と終了コードは `verification.json`、補正前後の時刻は `time-check.json`、実切断は `socket-cycle.json` に保存する。イメージ等とともにローカル保存とし、公開するのは集計と必要なハッシュ。

### 実行記録

| 操作 | コマンド・目的 | 結果、問題と対応 |
|---|---|---|
| ホスト基準採取 | `ip -j link/addr/route/rule show`（IPv4、IPv6の全経路）、KVM API照会、`timedatectl show -p NTPSynchronized` | KVM API 12、ホストNTP同期yes、試験prefixと重なる既存経路0。生の構成はローカル。 |
| 取得と初期化 | `fetch_images.py`、`lab.py prepare` 内の `qemu-img info/create/resize` と `cloud-localds` | 異なるoverlayとノード別初期化媒体を作成。取得障害と修正は台帳下に記載。 |
| 実起動 | `lab.py start` のKVM明示起動。Switchを先に起動し、3ソケットの待受けを確認してからクライアント起動 | 4台で `query-kvm` のpresent/enabledがtrue、QMP状態running。 |
| シリアルとフレーム | `verify.py` のローカルUnix接続とシリアルログイン、`ping -I`、QMP `set_link` | 通常サンドボックスはUnixソケット接続を拒否。承認付きホスト実行で復旧。シリアル出力のプロンプト混入とCRだけの改行に対応。AlmaLinuxの非特権 `ping -I` は拒否されたため、専用ゲスト内の診断権限で再実行。 |
| 実ソケット断 | `socket_cycle.py`、AのQMP `system_powerdown` と新プロセス起動 | Switchで `NETDEV_STREAM_DISCONNECTED` と `NETDEV_STREAM_CONNECTED` を取得。carrier単独では断を観測できなかった。 |
| 停止とpcap | `lab.py stop`（QMP `system_powerdown`）、`capture_summary.py` 内の `tcpdump -nn -r` | 初回4台の正常停止と3 pcapの解析に成功。 |

## 7. 基盤試験の実測

初回の比較対象は `run-07a-01`。QEMUは10.2.1、デバイスはvirtio。RSSは稼働中のQEMUプロセスのRSSで共有ページを含む。CPUは `ps` のプロセス生存期間平均で、負荷上限やゲスト性能を表す値として扱わない。

| VM | 起動OS／カーネル | KVM・シリアル | RSS (KiB) ／ CPU (%) ／スレッド | overlay割当 (bytes) |
|---|---|---|---|---|
| Switch | Ubuntu 24.04.5 LTS／6.8.0-147-generic | enabled、ログイン・命令成功 | 666036／12.7／8 | 68820992 |
| A | AlmaLinux 8.10／4.18.0-553.187.1.el8_10.x86_64 | enabled、ログイン・命令成功 | 613284／12.0／5 | 24387584 |
| B | AlmaLinux 8.10／4.18.0-553.187.1.el8_10.x86_64 | enabled、ログイン・命令成功 | 646888／12.5／5 | 24387584 |
| RADIUS | Ubuntu 22.04.5 LTS／5.15.0-203-generic | enabled、ログイン・命令成功 | 959464／5.0／6 | 120659968 |

同時稼働時のホストMemAvailableは10378516 KiB、Swap使用3936 KiB、load averageは約1.17／1.12／1.01。構成は合計5 vCPU／7 GiB。

| 独立リンク | ICMP両方向の正対照 | pcap全フレーム／所属外の既知MACを送信元とするフレーム | 停止後pcapのSHA-256 |
|---|---|---|---|
| A–S | 各方向2送信・2受信 | 90／0 | `88280ccf7fdfb5770d1f7824d8855dc8d1b2ceaae7746f8d77cac83eb27538d4` |
| B–S | 各方向2送信・2受信 | 49／0 | `104cd706e2559839687d572e7c1f3cd6d7dd6a08b53399e59f8511b8ed9946c4` |
| S–R | 各方向2送信・2受信 | 40／0 | `33f121d27f7dd466627d523dff06ed6c3d7bbcc8c2e03a23110c51a777b4b3c6` |

A→BとB→Aは、通常のARP解決と、相手MACを指定してARP解決を省くユニキャストの両条件で応答0。送信側pcapにはフレームがあり、対向リンクに送信元MACは出現しなかった。4 VMの専用NICとloopback、IPv4・IPv6のデフォルト経路なし、転送フラグ0を確認した。これは配線の隔離試験で、認証状態によるSwitch転送制御の合否は後続で測定する。

QMPによるA側Switch NICの操作でSwitch carrierは **1→0→1**、A側は1→1→1。リンクdown中に応答0、up後に2/2。A VMの停止・再起動による実ソケット断ではSwitch carrierは **1→1→1**、切断接続イベントを取得し、Switch→Aの応答は **2/2→0/2→2/2**。後続の認可解除をcarrier単独で設計できないため、QMP streamイベントなどの検知方法は後続レビューで扱う。

ホストの構成は起動前を基準に、4台稼働時と全試行の停止後を比較した。両時点ともIPv4/IPv6経路・ルール、リンク、アドレスの6区分の正規化SHA-256がすべて一致した。正規化ではアドレス寿命、経路残り寿命等の観測値を除外し、設定値とメンバー構成を比較した。生データと比較結果はローカルの `host-20261202`、`host-final` に保管。

### A6 時刻・保存・復元

ゲストの `date -u` をホスト時刻で挟んだ4サンプルから各ゲストの最短往復サンプルを選び、差の区間を求めた。VM間は各区間の全体幅、対ホストは区間端点の最大絶対値。いずれも逐次測定から得た上限で、表は ms。

| 試行 | 補正前 VM間／対ホスト | 補正直後 VM間／対ホスト | 5秒後 VM間／対ホスト |
|---|---:|---:|---:|
| 初回 `run-07a-01` 起動時 | 865.02／693.99 | — | — |
| 再試験 `run-07a-02` | 1646.88／1243.96 | 15.81／22.93 | 16.82／22.85 |
| 再試験原本からの復元 `run-07a-restore-02` | 431.49／732.81 | 12.56／20.30 | 12.90／20.33 |
| 初回原本からの復元 `run-07a-restore-03` | 349.43／829.65 | 14.53／23.07 | 15.83／22.82 |

起動時の自動同期では暫定基準100 msを満たさなかった。ホストのUTCを基準に4ゲスト内で時刻を補正すると、再試験・復元とも補正直後と5秒後に基準を満たした。長時間のドリフトと継続同期は未測定。証明書やOCSPの時刻に依存する試験は、試験開始前に再測定して基準を確認する。

初回の復元は4台のQMP起動まで成功し、Switchのシリアルと正常停止の待ちがタイムアウトした。別コピーにシリアル出力を保存して、Switchが `systemd-networkd-wait-online` を待ち、cloud-init完了まで約139秒かかることを確認した。シリアル待ちを120秒から300秒、正常停止待ちを60秒から180秒へ拡張した。初回復元コピーも待機後の正常停止で回収した。

正常停止済みの初回原本を別ディレクトリへ復元し、qcow2チェーンとコピー時のSHA-256を照合。復元先4台でKVM、仮想シリアル、各NoCloud instance-id、3本のリンクの双方向通信、A/B間の隔離を再確認した。復元後も原本のoverlayと署名検証済みベースのSHA-256が一致した。ゲストOSを再起動して停止時のディスク状態から復旧できることを確認し、復元先もQMPで正常停止した。シリアル起動ログとoverlayはローカル保管。

### レビュー対象

- A1〜A5はホスト権限、配布物、イメージ、起動・制御、配線の各確認を実施済み。A6の停止・保存・復元は成功し、時刻は補正した試行で100 ms以内を確認した。
- Unix Socketの実断ではSwitch carrierが維持された。今後の失効トリガーに使うQMPイベントや監視方法はレビュー対象。
- ゲスト時刻の起動時ずれを踏まえ、継続同期と時刻保証の方法は未決定。
- 07-Bの共通OSS構築と07-CのRADIUS実現性試験は未着手。

## 8. STEP 07-B 共通OSS構築計画（承認待ち）

公式情報の照合日 2026-12-03。以下はビルド対象の候補。環境への取得、依存導入、ビルド、実行は承認後に行う。A/BはAlmaLinux 8、SwitchはUbuntu 24.04の07-A停止済み原本から新規overlayを作る。RADIUSのゲスト構築と採用は07-Cで審議する。

### 8.1 配布物管理台帳の候補

| OSS・配置 | 候補版と修正状況 | 取得・署名・SHA-256 |
|---|---|---|
| wpa_supplicant／A/B | 上流2.12。公式配布一覧にSupplicant 2.12.1は確認できなかった。上流2026-1〜4を固定ソースと照合し、該当する未修正項目は公式パッチ適用または検証済み配布修正版を再提示する。無線・P2P・meshの無効化は露出評価に記録する。 | 公式の2.12 tar.gzと.asc。鍵の主指紋・署名・SHAは固定待ち。 [公式配布](https://www.w1.fi/releases/) · [上流勧告](https://w1.fi/security/) |
| hostapd／Switch | 上流2.12.1。外部RADIUSクライアントの2024-1、2026-5を受入の重点とし、修正差分が使用ソースにあることを確認する。 | 公式tar.gzと.asc。既存照合値 `994bfae6b4277401eb34a605c8183505408ee85eda4d9648366a4300aa04931c`。採用時に鍵指紋と署名を再検証。 [公式配布](https://www.w1.fi/releases/) · [2026-5](https://w1.fi/security/2026-5/) |
| OpenSSL／A/BとSwitch | 専用3.5.10 LTSを第一候補。上流は2026-12-01付でTLS 1.3 key-shareのCVE-2026-35190、X.509 CRL関連のCVE-2026-121482等の修正を公表。各OSの配布版は修正バックポートとTLS機能の照合後の比較候補。 | 公式tar.gz・PGP・SHA256。ダイジェストと鍵指紋の固定待ち。 [公式配布](https://www.openssl-library.org/source/) · [修正一覧](https://www.openssl-library.org/news/vulnerabilities-3.5/index.html) |
| Linux Bridge／Switch | Noble GAの6.8.0-147.147（07-Aで起動したABI）を比較基準。署名付き更新内で稼働カーネル・同ABIのmodulesをそろえる。Bridgeとnf_tablesのUbuntu修正状況はABI決定前に照合する。 | Ubuntu署名付きアーカイブ。image、modules、必要なmodules-extraのSHA個別固定待ち。 [Nobleパッケージ](https://packages.ubuntu.com/search?keywords=linux-image-generic&suite=noble) · [Ubuntu CVE](https://ubuntu.com/security/cves) |
| nftables／Switch | Noble 1.0.9-1ubuntu0.1。配布パッチとbuild-depsを再現し、nft CLIとlibnftablesを同一版で生成する。修正状況はUbuntu changelogとUSNで照合待ち。 | Ubuntu署名付きアーカイブのSourcesと.dsc、orig／debian tar。SHA固定待ち。 [公式ソースと依存](https://packages.ubuntu.com/source/noble-updates/nftables) |
| libmnl／Switch | Noble 1.0.5-2build1。Netlinkソケットとメッセージ処理に使用。Ubuntu changelogと上流の修正照合待ち。 | Ubuntu署名付きアーカイブ内の同版ソース・依存。SHA固定待ち。 [パッケージ](https://packages.ubuntu.com/noble/libmnl-dev) |
| libnftnl／Switch | Noble 1.2.6-2build1。nf_tablesオブジェクトの組立・解析とnftablesの依存。上流1.2.6の既存SHAはビルド仕様参照。Ubuntuのパッチを含む入力は別個に照合する。 | Ubuntu署名付きアーカイブ内の同版ソース・依存。SHA固定待ち。 [パッケージ](https://packages.ubuntu.com/noble/libnftnl11) |
| Open vSwitch／Switch | 公式LTS 3.7.1を第一候補、既存APIとの比較に3.3.9。両版はCVE-2026-34956修正を含む。カーネルdatapathは上記Nobleのin-treeモジュールを使用し、CVE-2026-139093のNoble判定が確認時点で評価待ちのため、採用前に再照合し未解決なら隔離検証可否を提示する。 | 上流の署名付きタグを検証し、検証済みコミットから生成するソースのSHA-256を固定する。リリースtarballで代替する場合はタグとの対応と信頼根拠を確認。 [公式配布](https://www.openvswitch.org/download/) · [修正告知](https://mail.openvswitch.org/pipermail/ovs-announce/2026-March/000392.html) · [Ubuntuカーネル判定](https://ubuntu.com/security/CVE-2026-139093) · [上流の署名手順](https://docs.openvswitch.org/en/latest/internals/release-process/) |

確定台帳はノード、配布元・suite、対象版・アーキテクチャ、ファイル、取得日時、検証鍵の主・署名鍵指紋、検証結果、SHA-256、修正根拠と未解決項目、依存の固定版、ビルド引数、出力ハッシュを記録する。Ubuntuは署名済みInReleaseからSources／Packages、各ファイルのSHA-256まで鎖を検証する。AlmaLinuxの依存は公式リポジトリの検証済みメタデータで版を固定し、RPM署名と各SHAを検証する。照合に失敗した物や未解決の修正判定が残る物は採用保留とする。

### 8.2 取得経路・権限とビルド

1. **推奨する取得経路** — ホストの既存HTTPS経路を現ユーザーで使い、公式配布先・署名資料と閉包化した依存一式を専用Git除外領域へ格納する。ホストにパッケージを導入せず、検証したbundleを読取り専用ISOで新規overlayへ渡す。VMに追加NIC・デフォルト経路・外部DNSを設けず、RADIUS専用リンクも外部へ接続しない。外部に見える通信はホストからの公式配布物取得に限る。ゲスト内での依存導入・kernel/module・試験用network namespaceの操作に専用ゲストの管理権限を使う。
2. **代替案** — 依存解決をオフラインで閉包化できない場合、L2試験リンクを持たない使い捨て取得VMに限り、QEMU user networkingで公式HTTPSへ接続する案を別途審議する。取得成果物は検証済みISOで渡し、取得VMと試験VMを同時接続しない。既存ホストネットワーク設定、NATルール、標準OpenSSLは変更しない。
3. **A/B・Switch共通** — 既存gcc/makeとゲスト由来の不足依存を使用。OpenSSLはPerl、C、makeで `Configure linux-x86_64 shared --prefix=<専用prefix> --openssldir=<専用設定dir> --libdir=lib`。ビルド・テスト後、成果物専用prefixへ導入。hostap系は `CONFIG_DRIVER_WIRED=y`、`CONFIG_CTRL_IFACE=y`（Unix）を固定し、Supplicantは `CONFIG_IEEE8021X_EAPOL=y`、`CONFIG_EAP_TLS=y`、`CONFIG_TLS=openssl` と `CONFIG_EAP_TLSV1_3=y` の固定版での有効性を確認する。hostapdは外部RADIUSクライアントを含め、組込みEAPサーバーを無効とする構成。必要なバイナリだけ専用prefixのOpenSSLに動的リンクし、ゲスト全体のローダ設定は変更しない。 [OpenSSL固定版ビルド資料](https://github.com/openssl/openssl/blob/openssl-3.5.10/INSTALL.md) · [hostap配布ソース](https://www.w1.fi/releases/)
4. **Switch方式A** — kernelはUbuntu検証済みimage・moduleを用い、`CONFIG_BRIDGE`、`CONFIG_NF_TABLES`、`CONFIG_NF_TABLES_BRIDGE`、module ABIを確認する。ビルド対象はlibmnl → libnftnl → nftables。配布ソースの `debian/rules` とbuild-depsを使用し、生成物は専用領域へ展開。Autotools、pkg-config、libedit、GMP、JSON/Jansson、xtables等の実依存と有効オプションをログに固定する。 [Netfilter公式](https://www.netfilter.org/projects/nftables/) · [Ubuntuソース](https://packages.ubuntu.com/source/noble-updates/nftables)
5. **Switch方式B** — `ovsdb-server`、`ovs-vswitchd`、診断ユーティリティを同一ソースでビルド。署名タグ経路はAutoconf、Automake、libtool、C、make、Pythonを含む。候補は専用prefix、DPDK無効、`datapath_type=system`、オフロード無効、OpenFlow 1.3。SSLビルドとlibcap-ngの実依存はconfigure結果で確認する。診断は閉じた名前空間と専用Unixソケット、専用DBを使う。 [OVS固定版ビルド資料](https://github.com/openvswitch/ovs/blob/v3.7.1/Documentation/intro/install/general.rst)

### 8.3 構築後の受入確認

| ID | 確認方法と予定証跡 |
|---|---|
| OSS-B01 | 各ビルド・テストの終了値、実行ファイルの版、ELF NEEDEDとプロセスの実マップ、OpenSSLの設定・provider・実ファイルSHAを照合。kernelは配布版、module ABI、起動後の機能で判定する。 |
| OSS-B02 | A/Bの有線SupplicantとSwitchの有線hostapdを専用環境で起動し、登録ドライバとソケット所有権を確認。同版のwpa_ctrl APIで `open/PING/STATUS/attach/detach/close` を検証する。TLS 1.3のビルド機能と選択suiteを汎用のローカルTLS fixtureで確認する。EAP-TLS 1.3の相互運用とRFC 9190の合否は07-C以降。TLS 1.2自動フォールバックは禁止。 |
| OSS-B03 | ゲスト内専用namespaceで一時Bridgeとvethを作成し、`NETLINK_ROUTE` のリンク通知・読戻し、`NETLINK_NETFILTER` のbridge familyテーブルの追加・ACK・dump・削除を確認。libmnl/libnftnl経由の応答、nftの読戻し、転送カウンタを採取する。 |
| OSS-B04 | 別の専用環境で `system` datapathを作成し、カーネル側dp/portとOVSDBの実状態を照合。専用UnixソケットでOVSDB JSON-RPCスキーマ参照と試験トランザクション、OpenFlow 1.3 Hello／Features／Barrierとフロー統計を確認する。初期dropを確認し終了後にnamespaceとDB・ソケットを回収する。 |

承認後にビルドスクリプト・設定テンプレートを追加し、以上の結果を実測で記録する。方式A/Bを共通条件で比較し、最終採用は別途レビューする。次のゲートは候補版・取得経路・専用ゲストへの依存導入と試験権限の承認。
