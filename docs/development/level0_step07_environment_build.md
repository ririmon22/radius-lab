# Level 0 STEP 07 — 環境構築記録

状態：STEP 07-A実行計画。承認待ち。読み取り専用の事前確認と公式配布案内の確認を実施。イメージ取得、スクリプト作成、VM起動、環境設定、試験は未実施。STEP 07-Bと07-Cは別ゲートとする。 [STEP 02](level0_step02_network_design.md) · [ビルド仕様](level0_build_specification.md) · [試験仕様](level0_step06_test_specification.md)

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

判定：承認待ち。成果物の構築・実測欄は実行後に追記する。
