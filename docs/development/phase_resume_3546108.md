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
