# 全Phase実装の再開記録

GitHubの `main` を `2dcd4c0` から `3546108` へfast-forwardした。同期前の作業ツリーはクリーン。午後のコミットは要求と試験の資料追加で、朝のPhase 0実装・証跡は引き継いだ。今回の指示を全Phaseの実装・途中確認の着手承認と扱う。各Phaseの合格、残存リスク受入、実機試験に必要な環境は個別に判定する。

## 今回の実装と確認

- Phase 0。Switchのrtnetlink監視で、起動時に解決したBridgeとアクセス2ポートへの通知を処理し、他のインターフェースの通知だけで両セッションを失効させない。対象ポートの変更、読取り異常、通知欠損・不整合、Bridge識別子変更では既存の閉鎖処理へ進む。既存のSTA鮮度、認可期限、カーネルリースを利用する。
- 固定wpa_supplicant 2.12ソースと既存libmnl/libnftnlによるローカル `make all test` は終了0。既存単体試験と、関係ないポート、アクセス変更、Bridge削除、切詰め、オーバーランのデコーダ試験を実行。更新後のSwitchによる4VM転送は未実施。朝の実測は朝のバイナリに限り有効。
- Phase 1。専用A/Bゲストの読取り確認でMACsecモジュール実体を確認した。既存Supplicantバイナリは有線EAP-TLS構成。libnl開発用pkg-configを確認できず、MKA対応の別出力用ビルド手順を追加した。シェル構文検査終了0。ビルド・EAPOL共存・MKA動作は未実施。ローカル証跡は `run-07c-01/phase1-preflight-{a,b}-01.json`。
- Phase 2〜6は午前の設計段階。MKAとSecYの統合、EAPトンネル方式確定、模擬Evidenceとペア鍵配送、商用Switchでの検証が残る。

## 午後資料との照合

[機能選定17](../requirements_extraction/17_system_function_selection.md)は採用レビュー用として参照。Phase 0の監視変更はSF08・22・25、Phase 1のビルド前提はSF30・33〜42に対応する。根拠条項は機能台帳に従う。[依存19](../requirements_extraction/19_oss_and_build_dependencies.md)にゲストでの確認結果と候補設定を反映した。

| [検証18](../requirements_extraction/18_security_verification_items.md) | [特性20](../requirements_extraction/20_system_security_properties.md)と現在の差分 |
|---|---|
| SV-01 | SP-01・02・06・07・11。試験CA構成で認証・認可・疎通の既存証跡あり。同一試行の全相関、鍵ファイル権限、独立認可拒否をまとめた正式試験は未実施 |
| SV-02 | SP-10。試験CAでCRL・OCSPの認証段階の証跡あり。失効前後の製品転送の一連の試験と直接信頼構成は未実施 |
| SV-03 | SP-07。製造者IDevIDと実機の鍵保護が揃う場合の試験。未実施 |
| SV-04 | SP-02・03・05・07・08。端末間の事前共通CAK/CKNを独立したEAP鍵素材から分離する設計。MKA、SA、MACsec、鍵更新とも未実施 |
| SV-05 | SP-04・05。受信SecYの完全性・リプレイ保護試験は未実施 |
| SV-06 | SP-03・09・11。既存Phase 0で停止中の新規・復旧と成立済み・期限境界を別試行で確認。正式の一連の試験、MACsecを含むPhase 2条件は未実施 |
| SV-07 | SP-03・12・13。最終EAP成功前の模擬評価、評価済みペア配送と受領確認は未実装・未実施 |

現在の開発資格情報はOpenSSL生成のローカル試験CA、CRL、OCSPを使用。自己署名リーフ直接信頼は対応確認後の独立構成で、信頼解除とCA構成の失効の証跡を別に扱う。正式試験ではSV-01〜07の正常経路で複数特性をまとめ、既定の代表異常を別入力にする。

## 次の再開地点

Phase 0更新版を専用Switchでビルドし、無関係なリンク通知中の通信継続、対象carrier断後の閉鎖を実測する。実stream切断の専用監視とNetlink遅着時の独立閉鎖は別件。Phase 1は署名とSHA-256を照合したlibnl開発依存を既存のオフライン搬入手順で揃え、別出力のSupplicantをビルドする。通常のEAP-TLSを正対照とし、MKAのフレームだけを端末間で中継できる構成か確認してからPeer/Key Server/SAを実測する。製品の同一ポートでの802.1XとMKA・MACsecの共存はPhase 6の未確認事項として維持する。

## Phase 1 続きの実測

- 署名済みAlmaLinux BaseOSのrepomd、primary SHA-256、RPM署名とダイジェストを確認した。初回は実行版libnl3の再導入をRPMが拒否し、事前検査で停止。A/Bの既存実行版を維持し、同版の開発RPMだけを導入した。ISO切替直後の旧媒体読取りエラー後、新媒体の照合と両ゲストのビルドは成功した。[版・ハッシュ・実リンク](../requirements_extraction/19_oss_and_build_dependencies.md)
- SV-04の部分試験。専用Bゲストの新規ネットワーク名前空間内にveth対を置き、別々のwpa_supplicantプロセスを `macsec_linux` ドライバで起動した。共通のCAK/CKNは専用OpenSSLで試行時に生成。LinuxのMACsec状態から有効なTX SA 2件・RX SA 2件を集計し、終了0。試験後に専用プロセスと名前空間を停止・回収した。鍵値は証跡に含まない。[試験スクリプト](../../scripts/phase1/check_mka.sh)
- 証跡はローカル `run-07c-01/phase1-build-{a,b}-02.json` と `phase1-mka-b-01.json`。2 VM間・Switch経由のMKPDU転送、同一ポートでのEAP-TLS共存、Key Serverと両端の役割相関、鍵不一致、切断と再同期は未検証。今回のSA観測はリンク層の機密性やアプリ受信を証明しない。
- 次は専用4VMでEAP用とMKA用のEAPOLの転送境界を確認し、通常のEAP-TLSを正対照にMKAピアを別々のA/Bゲストで動かす。Phase 0の最新Switchについては4VM回帰が残る。

## 4VM回帰・MKA・MACsec

最新Phase 0 Switchの専用ゲストビルドと、認証・認可、無関係なリンク通知後の継続、対象ポート断・復帰後の閉鎖を実測した。Phase 1・2の別VMでの正常経路、UDP送受信、試験用トリガーによるSAK更新と連続UDPを[4VM実測記録](phase1_2_protected_trials.md)に追加。Phase 3は固定ソース調査に着手。異常系、正式な合格判定、商用Switchの検証は記録の残件欄を参照。

## 運用初期化とPhase 3再開地点

Switch ControllerにEAPOL振り分け、閉鎖確認後のBridgeマスク設定、終了・失敗時の復元を統合した。4VM正常経路と隔離名前空間での既存ビット保持・競合試験を[運用初期化](phase2_operational_init.md)に記録。Phase 3は[固定ソースの候補比較](phase3_teap_source_review.md)まで進み、TLS 1.3の導出とCrypto-Bindingを両側で確認できる固定版の選定が再開地点。Phase 4・5は未着手。Phase 6の実機条件を同資料に記録。

## Phase 3共通コンポーネントと独立試験

TLS 1.3 TEAPの鍵導出とCompound MAC、模擬Evidenceの評価、評価済みペアの世代・期限・受領管理を独立コンポーネントとして実装し、単体確認した。実TEAPの採用判定・統合実測は保留。次は固定版のSupplicant／FreeRADIUSの状態機械への結線と、専用OpenSSLを使う隔離プロファイルでの正常・結合不一致試験。[実装と再開地点](phase3_tls13_components.md)

## Phase 3固定版への結線

wpa_supplicant 2.12とFreeRADIUS 3.2.11のTEAPにTLS 1.3の鍵導出を接続した。既存EAP-TLSスタックと分けてビルドし、内側EAP-TLSとCrypto-Binding、保護されたResultを成功条件とする。ビルド、設定、単体及び実通信の判定は[固定版への接続記録](phase3_teap13_integration.md)に集約する。Phase 4〜5の統合は、Phase 3の実通信と拒否動作の確認後に再開する。

## Phase 3再試験とPhase 4の再開地点

修正版の4VMで正常通信、結合不一致時の最終EAP-Failure、Bだけ認可された状態での遮断、65秒後の遮断維持を確認した。元の読取専用ISOを復元し、試験プロセスの終了を確認した。[Phase 3再試験結果](phase3_teap13_integration.md)

Phase 4は、版付きのChallenge／Responseと、TLSから独立に取得したSession-Idを使う署名済みEvidenceの受理・拒否を単体およびOpenSSL相互TLS上で確認した。再開地点は、独自レコードの搬送方式を固定した上で、両OSSのCrypto-Bindingから最終Resultまでの状態機械へ接続するところ。[Phase 4実装状況](phase4_evidence_exchange.md)

2026-12-05は失効情報を更新し、修正版で `teapdec05good`／`teapdec05bad` が合格した。元のISOへの復元と専用プロセスの終了を確認。Phase 4はVendor-Specific TLVと評価完了を判定する共通APIの相互TLS試験まで進んだ。次は両OSSへの接続と4VM実測。詳細は[Phase 3](phase3_teap13_integration.md)と[Phase 4](phase4_evidence_exchange.md)。

PEN未割当でも進める隔離方式として実験EAP Type 255を選定し、OpenSSL相互TLSでフレーミングと評価判定を確認した。配備用Vendor-Specific TLVの設定APIは維持。次は固定版両OSSの内側方式の状態機械、登録情報と最終Resultゲートへの接続。 [Phase 4の実装・残件](phase4_evidence_exchange.md)

Phase 4の証明書指紋による登録選択と、無鍵の第2ラウンドのゼロIMSK導出をOpenSSL相互TLSで確認した。固定版の次の再開地点は、第1結合後のType 255、評価後の第2結合、最終Resultの状態遷移を両OSSに接続するところ。 [実装と残件](phase4_evidence_exchange.md)

Phase 4の固定版OSS統合は、隔離TEAP正常・不一致、4VM正常 `phase4good01`、片側不一致 `phase4bad01` まで合格。Phase 5は共通CAK／CKNとペア受領状態の単体確認まで進んだ。再開地点は別々のTEAPセッションからペア・世代を確定し、鍵素材を配送してMKAと転送条件へ接続するところ。 [実測・再開地点](phase4_evidence_exchange.md)

Phase 5の待ち合わせ、世代台帳、鍵とACKのフレーミング、端末側保留を独立した2本のOpenSSL相互TLSで確認した。再開地点は、固定版両OSSの保護された最終Resultを保留して、実TEAPのポーリングと配送・ACKを接続するところ。その後にKaYとSwitchの動的ゲートを実装する。[Phase 5の実装・残件](phase5_delivery.md)

Phase 5の固定版パッチをビルドし、隔離実TEAPで両端ACK後の成功と片側世代拒否を確認した。次の再開地点は、外側EAP成功から権限限定IPC・KaYへ鍵素材を渡し、認可世代とSAをSwitchへ伝えるところ。Phase 5の4VM通信は未試験。 [実測と残件](phase5_delivery.md)

Phase 5の配送CAKを外側EAP成功後に専用IPCでKaYへ渡し、4VM正常 `kaygood10` と片側ACK未完了 `kaybad02` を確認した。次は製品Switchの独立リースと認証済み世代・SA通知、RADIUSの周期回収、無応答試験を接続する。 [実測と残件](phase5_delivery.md)

接続中の再確認の要件・実装境界・試験状況は [Phase 5 接続中の再確認](phase5_periodic_recheck.md) を参照。

Phase 5再確認は、固定版FreeRADIUSの同一TEAP内で認証とEvidenceを独立記録するパッチをビルド済み。端末単位の台帳・期限タイマー・Switch通知への接続が残る。 [作業記録](phase5_periodic_recheck.md)

接続台帳とSwitchリースの共通部を連結試験済み。Authenticator・FreeRADIUS・Switchの実プロセス接続と実通信が再開地点。 [作業記録](phase5_periodic_recheck.md)

Switchの段階別nftables書込み・読戻しを通常プロセスに接続。認証済み通知とSA判定の接続、カーネル試験、実通信は継続事項。 [作業記録](phase5_periodic_recheck.md)
