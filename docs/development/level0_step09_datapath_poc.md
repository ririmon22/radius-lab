# Phase 0 STEP 09 — 認証・認可とデータパス制御

STEP 08の条件付き合格を受け、既存4VM、独立Unix Socketリンク、FreeRADIUS 3.2.11限定改修、専用OpenSSL 3.5.10、hostapd 2.12.1、wpa_supplicant 2.12、[STEP 08のC診断](level0_step08_eap_tls_demonstration.md)を使用した。Switchの既存Ubuntu 24.04とカーネル6.8.0-151-generic、07-Bで構築したnftables 1.0.9を使用した。環境変更はラボゲスト内の一時ブリッジと専用テーブルに限定する。

## 責務と制御境界

```mermaid
flowchart LR
  A[Supplicant A] -->|EAPOL| H[hostapd lan-a / lan-b]
  B[Supplicant B] -->|EAPOL| H
  H <-->|RADIUS/UDP · radius0| R[FreeRADIUS・証明書検証・登録判定]
  H -->|STA応答・ポート別| M[認証状態監視]
  L[carrier観測] --> M
  M --> G[試行世代・独立したローカル認可]
  G -->|対の期限付き要素| N[bridge family nftables]
  A <-->|データ| S[専用Linux Bridge]
  S <-->|データ| B
  N --> S
```

`lan-a`／`lan-b`のみを新規ブリッジ `br-rlab09` に接続する。先に `bridge rlab09` の既定dropを作成し、ブリッジへの入力・出力・端末間転送を制御する。アクセスポートの固定MACから届くEAPOLはローカル入力でhostapdに渡す。EAPOLを対向端末へ通す転送ルールは作らない。転送許可は双方向のポート対と送信元MACを照合し、Phase 0で対象とするARP・IPv4・IPv6に限定する。S–Rの`radius0`はブリッジ外で、IPv4／IPv6のルーティングは無効。 [Linux Bridge資料](https://docs.kernel.org/networking/bridge.html) · [nftables公式マニュアル](https://netfilter.org/projects/nftables/manpage.html)

認証監視はhostapdのローカル制御ソケットの`STA <MAC>`とポートcarrierを使用する。`AUTHORIZED`はNASでの現行状態の観測であり、データパス許可はローカル認可と一致した場合にだけ、2方向を一つのnftトランザクションで更新する。PoCの認可入力はrootの専用ディレクトリのJSONで、監視プロセスの起動ごとの識別子と観測世代を含める。観測が欠けた場合や古い世代では要素を空にする。更新停止時は3秒のカーネル保持期限で自動失効する。

PoCの適用と読戻しには構築・診断用の`nft -f -`と`nft -j list`を使用する。製品用Cアプリの候補は、認証要求・イベント用の`wpa_ctrl_request`／`wpa_ctrl_recv`、リンク監視用のrtnetlink、適用用のlibmnl／libnftnlとnf_tables Netlinkのバッチ、カウンタ・要素ダンプ。従来仕様の候補APIを維持する。 [ソフトウェア詳細設計](level0_step06_detailed_design.md) · [hostap制御API](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html)

後続のMKAは認証用EAPOLの中継と別の規則として識別する。MACsec暗号文の転送許可も一般平文やEAP成功から独立した条件で作る。Phase 1／2では、予約マルチキャストとBridgeのフィルタ条件、MKAに限った制御転送、A/B終端と暗号文の透過を実測する。 [端末間保護の設計](e2e_architecture.md)

## OVS比較と採用判断

Linux Bridge＋nftablesをPhase 0の先行候補に維持する。OVSDB／OpenFlowの比較計画は維持する。2026-12-03に確認したUbuntuのCVE-2026-139093のNoble評価は `Needs evaluation`。修正済みABIを公式に確認できるまでOVS Kernel Datapathの採用は保留。 [Ubuntuの評価](https://ubuntu.com/security/CVE-2026-139093) · [STEP 07のOVS結果](level0_step07_environment_build.md)

## 4VM実測

主試行は2026-12-03の `trial08`。成立済み通信のLOGOFFは `trial06` の証跡を使用した。C診断の`accept-live`は認証完了とTLSプロファイルを確認して終了し、Supplicantを稼働させたままにする。RADIUSの登録許可とhostapdのポート認可を記録した後、Switch側の認可世代とnftablesのカウンタを別に集計した。

| ケース・要求 | 実際の送受信と判定 |
|---|---|
| 双方未認証、Aのみ、Bのみ · SW-01 | 各ケースで双方向のpingは受信0。UDPマーカーは発信側で各1、対向とS–Rでは0。許可カウンタ増分は両方向0、転送drop増分は各ケース5。 |
| 両端認証済み・ローカル認可なし · SW-01 | A/BのNAS認可は両方真。Switchの許可要素は空。双方向ping受信0、対向UDPマーカー0、許可カウンタ増分0。 |
| 両端認証・現世代認可あり · SW-01 | 双方向pingは各1送信・1受信。UDPマーカーが対向リンクに各1。許可カウンタはA→B／B→Aとも7増加。S–Rへのマーカー流出は0。 |
| 成立後のA LOGOFF · SW-08 | `trial06` で許可中の双方ping成功後にAへLOGOFF。BだけがNAS認可済みとなり、両方向ping受信0、対向マーカー0、両方向の許可増分0、転送drop増分4。 |
| 監視ソケットの喪失・復旧 · SW-03／08 | Switchゲストでlan-aの制御ソケット名を退避して監視失敗を発生させた。両方向受信0。復旧後、NASでは両端認可済みでも旧許可のままでは受信0。 |
| 古い認可入力・監視再起動 · SW-04 | 世代5を世代7に再投入しても両方向受信0。世代7の認可を適用すると双方向pingとUDP観測に成功。監視再起動で起動識別子が変わり、残存していた認可入力では両方向受信0。 |
| 監視プロセスの停止 · SW-03／06 | `SIGSTOP`完了後、約2,858 msでカーネルの許可集合が空になったことを読戻した。その後のpingは両方向受信0。停止期間は更新の成否に依存せず、既存のカーネル期限で失効した。 |
| リンク切断・再接続 · SW-08／NET-02 | SwitchのA側NICにQMP `set_link` を用い、Switchゲスト自身でcarrier 0→1を確認。切断時と再接続直後は両方向ping受信0、対向マーカー0、許可増分0。切断時のパケットはブリッジ到達前にも遮断されるため、転送drop増分は0だった。 |
| 管理・別プロトコル経路 · SW-07 | 両側未認証とAのみの各ケースで、管理ルート相当のUDP、RADIUS側MAC宛UDP、broadcast、multicast、未知unicast、タグ付きIPv4、IPv6 ND、ARPを各端末から送信。各ケース計16マーカーを発信リンクで観測し、対向およびS–Rは0。転送drop増分14、ローカル入力drop増分10。 |

UDPマーカーの集計では、ICMP到達不能通知内に引用された元パケットを別のUDPフレームとして数えない。カウンタには通常のARP・ICMP等も含まれる。VM間の時計差上限は試験前179.8 ms、試験後180.9 msで暫定100 msを超えた。パケットの相関は試行マーカーと各リンク、期限の測定は実行ホストの単調時計を使用した。別VM間の時刻だけで検知・遮断遅延を判定していない。

### 再実行と切り分け

- 役割別の読取り専用ISOで `scripts/step09` のファイル、STEP 08のC診断コード、役割別試験素材を搬入する。`run_switch_trial.py <既存run> <新規試行名>` は専用NASとRADIUSを起動し、ブリッジとルールを構成して試験後に除去する。成立後のLOGOFFだけを追加観察する場合は`--logoff-only`を使用する。
- 初期試行ではブリッジへの入力を全てdropしたためEAPOLまでhostapdに届かなかった。アクセスポートの固定送信元からのEAPOLだけをローカル入力に追加した。旧試行のデーモンが待受を保持した際は旧試行プロセスだけを止め、待受の重複確認とPIDを追跡できる起動方式に修正した。端末内のインターフェース指定pingは専用ゲスト内で権限付きで実行した。
- IPv6 NDの試験オプションは識別子長に合わせて8バイト単位に調整した。反復LOGOFF直後にEAPが再成立しない試行があったため、LOGOFFによる遮断と、観測喪失後の旧認可拒否は独立した証跡にした。直後の再認証を合格に含めない。
- 証跡はローカルの `.radius-lab-local/run-07c-01/step09-trial06.json`、`step09-trial08.json` と3リンクのfilter-dump。 `summarize_trial.py <結果JSON> <pcapディレクトリ> <試行接頭辞>`で集計した。秘密鍵、共有秘密、生pcapはGit登録対象外。

## 残課題と移行判定

- **SW-02／06。** RADIUS断での既存・新規セッション処理、認証の絶対期限と転送リースの短い方による制御、連続送信中の最後の成功パケット時刻は未実施。3秒リースの停止時の失効は実測済み。
- **SW-04／08、NET-02／03。** 旧世代の認可入力は拒否を実測。実Netlink応答の遅着・逆順、短い再認証をポーリング間で見落とす場合、実Unix Socketのstream断でcarrierが維持される場合の監視・遮断は未実施。再接続のみの開通抑止を確認した。実機向けrtnetlinkと仮想環境向けのQMP監視はアダプターを分離する。時計差の暫定上限超過は継続課題。
- **運用・比較。** OVS Kernel Datapathが評価保留のため、同条件のOVS比較と停止時挙動は未実施。FreeRADIUSの仮採用条件である保護された失敗通知、限定改修の安全性、OCSP／CRL配布・期限監視を引き継ぐ。
- **STEP 10レビュー。** Linux Bridge＋nftablesを先行方式としてレビューに提出できる。製品用C制御層の着手はユーザーレビュー後。許可世代の根拠、監視喪失、実期限、OVS比較を未完の受入項目として維持する。
