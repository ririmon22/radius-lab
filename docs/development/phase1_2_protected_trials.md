# Phase 0回帰と4VMでのMKA・MACsec実測

基準は `00c68b8`。既存の隔離4VM、固定版OSS、別アクセスリンクとS–R経路を使用。期限が近いOCSP応答を同じ試験CAとサーバー証明書で更新し、OpenSSLによる署名・対象確認を経て読取り専用ISOで搬入した。CRLや暗号プロファイル、端末証明書は既存構成。

## Phase 0回帰

`p1reg01` のSwitchは `6def4ab` を含む最新コードから専用ゲストでビルド。SHA-256は `cbd9ff7f06efe502761e4adae9434d68dfc178ccfa82fe6701bc2b1818e8f680`。ゲストの `make all test` と既存の単体／リンクイベント試験は終了0。

| 区間 | 判定と証跡 |
|---|---|
| 初期閉鎖 | 双方向ping不達。試験マーカーは発信側のみ。 |
| A/B認証・認可 | 双方 `authentication=success`、認可allow、転送適用、双方向pingと対向マーカー各1件。 |
| 無関係なveth通知後 | 追加・up・削除の後に世代15/15、認可allow、双方向pingと対向マーカー各1件を維持。 |
| 対象ポート断・復帰 | QMPのcarrier 0→1に対して転送閉鎖、リース0、両区間とも双方向ping不達・対向マーカー0。 |
| S–R経路 | 一般通信試験マーカー0。 |

ローカル証跡は `run-07c-01/phase1-p1reg01.json` と3リンクpcap。無関係な通知の前後を観測した。通知と同時のサブ秒の連続通信測定、実Unix stream断、遅着ACKによる回帰は別件。

## 4VMの保護転送方式

- Switchの `--protected` は既定dropと両端の現行認可に基づく有限リースを維持する。アクセス間は端末MACと入出力ポートを限定し、PAEグループ宛のEAPOL type 5とMACsec EtherTypeに絞る。IPv4・IPv6・ARPの平文転送はこのモードに含めない。
- Bridgeの `group_fwd_mask=8` だけを適用した `p1secure01` ではAのEAP-TLSが成立せず、RADIUS認証要求の進行を確認できなかった。成功した試験では、二つのアクセスポートから入るEAPOLのうちtype 5以外をbridge preroutingの `meta broute set 1` で元ポートのローカル処理へ戻した。この試験用nftables規則は [protected_trial.py](../../tests/phase1/protected_trial.py) が適用・回収する。Controllerの運用初期化に統合する作業は残る。 [Linux v6.8 bridge受信](https://github.com/torvalds/linux/blob/v6.8/net/bridge/br_input.c) · [bridge meta式](https://github.com/torvalds/linux/blob/v6.8/net/bridge/netfilter/nft_meta_bridge.c)
- 同じ `access0` で、wpa_supplicant 2.12の既存 `wired` プロセスをEAP-TLS専用、別の同版 `macsec_linux` プロセスを事前共有MKA専用にした。固定版の `wpa_supplicant.c` は事前共有MKAを非EAPネットワーク設定から初期化し、`driver_macsec_linux.c` とKaYはMACsecドライバとMKAを担当する。プロセス分離は既存EAP鍵素材とCAKを分離し、実測の構成に限定する。CAKとCKNは専用試行用に生成し、保護されたローカル資材だけで共有。

## SV-04の結果

| 試行 | 条件と実測 | 判定 |
|---|---|---|
| `phase1-mka-b-01` | Bゲスト内の単一名前空間veth対。有効TX/RX各2 | 過去の隔離予備試験 |
| `p1secure02`、`p1secure03` | A/B別VM・Switch経由。両端で先にEAP-TLS成功、同じアクセスIFでMKA開始後も成功状態。各端末で有効TX/RX各1。アクセスpcap上で両端のLive Peer List、AからのDistributed SAK、Bの初期広告後にAがKey Serverとして通信したことを照合 | Phase 1正常経路の成立を確認。異常時の共存・復帰は未確認 |
| `p1secure03` | MACsec IFを使うpingが各方向2/2、MACsec IFに束縛したUDPアプリも両方向で受信と応答を確認。アクセスpcapは暗号化ビット付きMACsecフレーム。認証用EAPOLは対向へ未到達、MKAは両側で観測、S–RでMKA・MACsecは0。未認証時と認可後の平文試験でも対向マーカー0 | Phase 2の双方向保護と平文遮断を確認。完全性・リプレイ異常のSV-05は未実施 |

証跡は `run-07c-01/phase1-p1secure*.json` とSwitchの3リンクpcap。 [要約スクリプト](../../tests/phase1/summarize_protected.py) はEAPOL種別、Peer List、Key Serverフラグ、Distributed SAKの鍵番号、MACsecの暗号化フラグだけを集計する。鍵値や暗号文は通常証跡とGitへ含めない。

### SAK更新と連続UDP

`p2rekey01` はAだけに専用試験用ビルドを使用し、ローカルUnix制御口から上流の `ieee802_1x_kay_new_sak()` を呼び出す。通常版にこの操作は含まれない。初回ビルドはゲストに `patch` がなかったため停止し、固定ソースの変更点を照合するPython 3スクリプトで別ディレクトリに構築した。SHA-256は `317144d151553790e64f2b749043197496a02399458bc52a6a5e9ff797738a0d`。

両端はMACsec IFに束縛したUDPを約16秒間、10 ms目安で連続送信。途中の更新要求は `OK`。双方のアクセスpcapでA発のDistributed SAK鍵番号1から2、および暗号化されたSecTAGのAN 0から1を観測した。各アクセスリンクでAN 0は1766件、AN 1は1349件。S–RにMKA・MACsecとも0件。Aは1524件、Bは1520件を受信し、各端末が観測した最初と最後の連番の間に欠番はなかった。受信間隔の試行全体最大はA 43.370 ms、B 39.977 ms。送受信器の開始・終了は別時刻のため、総送信数と対向総受信数は一致しない。この間隔を鍵更新だけに帰属することはできない。ローカル証跡は `phase1-p2rekey01.json`、3リンクpcap、`phase1-rekey-build-a-02.json`。

### 残件とPhase 3の着手点

SV-04正常経路は4VMで成立。EAP再認証中の競合、MKA鍵不一致・タイムアウト、アクセス断後の再同期、通常運用の更新契機と反復、SV-05は未実施。カーネル状態を確認できない時の独立閉鎖は既存保留を継続。試験用コマンドを製品ビルドへ入れない。

Phase 3の固定ソース調査を開始した。wpa_supplicant 2.12にTEAPのビルド入口とCrypto-Binding処理がある。FreeRADIUS 3.2.11の `rlm_eap_teap.c` はTLSセッション生成でTLS 1.3を許可しない。RFC 9930はTLS 1.3でRFC 9427の導出を要求するため、TLS 1.3制限だけを外す改修を採用しない。次はSupplicantとRADIUSの両方についてTLS 1.3の導出・Crypto-Bindingを実装済みの固定版候補を照合し、既存EAP-TLSと分離した隔離プロファイルで確認する。TLS 1.2へ切替えていない。 [RFC 9930](https://www.rfc-editor.org/rfc/rfc9930.html) · [RFC 9427](https://www.rfc-editor.org/rfc/rfc9427.html)

A/BのSecYが残っていないことを確認し、元の読取り専用ISOに復帰した。RADIUSには有効期限を更新した試験用OCSP媒体をマウントした状態で残し、各試行の専用RADIUSプロセスは終了した。
