# 一次資料・根拠台帳
確認日 2026-12-04。IEEEは公式概要（B）、RFCは本文または公式掲載内容（A/B）、NISTは採用評価の方法論（B）。IEEE原文を取得できていないため条項番号を推定しない。
| ID | 出典・参照箇所 | 支持する内容・限界 |
|---|---|---|
| E1 | [IEEE 802.1X WG](https://1.ieee802.org/security/802-1x/) 公式概要、2020版 | ポートアクセス制御、認証、MKAによる保護通信の支援。個別状態遷移・必須条件は原本待ち |
| E2 | [RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) §§2.1,2.2,2.3,2.4,5.3–5.8 | TLS内認証・鍵素材、失効、認証済み情報による認可、再開、プライバシー。§5.4は信頼アンカーを除くチェーン失効確認、§5.6は未認証Identityではなく認証済み情報を認可に使用。§5.7は再開時のポリシー評価。即時の既存通信切断は別要求 |
| E3 | [RFC 2865](https://www.rfc-editor.org/rfc/rfc2865.html) §§4,5.11,5.27,5.29 | 認証応答、Filter-Id、Session-Timeout、Termination-Action。独自の登録DBや停止時継続時間は規格指定ではない |
| E4 | [RFC 3579](https://www.rfc-editor.org/info/rfc3579/) §3, §4、[RFC 3580](https://www.rfc-editor.org/info/rfc3580/) | EAP搬送時のMessage-Authenticator、RADIUSのセキュリティ制約、NAS連携。従来UDPは通信全体の機密性を保証しない |
| E5 | [RFC 5280](https://www.rfc-editor.org/rfc/rfc5280) §§4–6、[RFC 8446](https://www.rfc-editor.org/rfc/rfc8446) §4.4.3, §4.4.4, §9 | 証明書パス・期限・用途、TLS署名とFinished。9190が参照するTLS基準版。現行更新との差分は別途監査 |
| E6 | [RFC 6960](https://www.rfc-editor.org/rfc/rfc6960) §§2,4 | OCSPの対象・状態・応答検証。失効配布の運用時間は別要求 |
| E7 | [RFC 5247](https://www.rfc-editor.org/rfc/rfc5247.html) EAP鍵管理フレームワーク、[RFC 9190](https://www.rfc-editor.org/rfc/rfc9190.html) §2.3 | 鍵素材の用途・配送境界・導出。内部照合なしのpcapのみでは証明不能 |
| E8 | [RFC 9765](https://www.rfc-editor.org/info/rfc9765/) | RADIUS/1.1のMD5除去に関する選択肢。従来RADIUSと別プロファイル、採用は未決定 |
| E9 | [NIST SP 800-160 Vol.1 Rev.1](https://csrc.nist.gov/pubs/sp/800/160/v1/r1/final) | システムの保護要求、検証・妥当性確認と採用判断の方法論。特定プロトコルの性能閾値を規定しない |
| E10 | [IEEE 802.1AR WG](https://1.ieee802.org/security/802-1ar/) 公式概要 | DevID、機器に結びつく資格情報。管理操作、暗号suite、鍵保護の細部は原文待ち |
| E11 | [IEEE 802.1AE WG](https://1.ieee802.org/security/802-1ae/) 公式概要 | MACsecの機密性・完全性・データ送信元認証、MKAによるSAK配送、XPN、リプレイ保護関連機能、dk-2023。2018版・Cor1・追補の詳細適用条件は原文待ち |

旧[基準台帳](../01_reference_standards.md)は履歴資料。今回の引用元の確認は新体系の根拠を支持する範囲であり、全RFC原文・最新更新・errataの逐条監査は未完了。原本取得後、E1/E10/E11の個別行に条項・PICS・適用条件・規範語を追加する。
