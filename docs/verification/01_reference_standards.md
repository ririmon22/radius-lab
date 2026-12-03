# 基準規格台帳
確認日 2026-12-04。固定ベースラインと現行更新を分ける。IEEE本文は取得未了、公式概要確認済み。RFCの全規範語・errataの逐条監査は未完了。
| ID | 基準 | 一次資料 | 適用範囲・更新 |
|---|---|---|---|
| X | IEEE 802.1X-2020 | [WG](https://1.ieee802.org/security/802-1x/)、[SA](https://standards.ieee.org/ieee/802.1X/7345/) | PAE/EAPOL/MKA。2026 Cor1の版・適用差分要確認 |
| AR | IEEE 802.1AR-2018 | [WG](https://1.ieee802.org/security/802-1ar/) | DevID。ML-DSA追補 [AReg](https://1.ieee802.org/802-1areg/) は別適用範囲、発行版確認要 |
| AE | IEEE 802.1AE-2018 | [WG](https://1.ieee802.org/security/802-1ae/)、[SA](https://standards.ieee.org/ieee/802.1AE/7154/) | Cor1-2020を含める。dk-2023は追加機能として別評価 |
| EAP | RFC 3748 | https://www.rfc-editor.org/rfc/rfc3748 | EAP |
| RAD | RFC 2865 | https://www.rfc-editor.org/rfc/rfc2865 | RADIUS/UDP |
| RE | RFC 3579 | https://datatracker.ietf.org/doc/html/rfc3579 | EAP搬送、Informational、5080更新 |
| RX | RFC 3580 | https://www.rfc-editor.org/rfc/rfc3580 | 802.1X連携、Informational |
| ET | RFC 5216 | https://www.rfc-editor.org/rfc/rfc5216 | EAP-TLS、9190等で更新 |
| ET13 | RFC 9190 | https://www.rfc-editor.org/rfc/rfc9190 | TLS1.3利用、9965更新 |
| TLS | RFC 8446 | https://www.rfc-editor.org/info/rfc8446/ | 9190が参照する歴史的基準。9846により廃止 |
| TLS-new | RFC 9846 | https://www.rfc-editor.org/info/rfc9846/ | 現行TLS1.3差分の条項監査は未了 |
| PKI | RFC 5280 | https://www.rfc-editor.org/rfc/rfc5280 | 証明書・CRL |
| OCSP | RFC 6960 | https://www.rfc-editor.org/rfc/rfc6960 | OCSP |
| EK | RFC 5247 | https://www.rfc-editor.org/rfc/rfc5247 | EAP鍵管理 |
| MPPE | RFC 2548 | https://datatracker.ietf.org/doc/html/rfc2548 | Informational、鍵属性 |
| RA | RFC 7268 | https://www.rfc-editor.org/rfc/rfc7268 | IEEE 802向け属性 |
| R-ADD | RFC 5080/7499/9765 | https://www.rfc-editor.org/info/rfc5080/ | RADIUS更新・拡張候補、適用精査未了 |
| E-ADD | RFC 8996/9191/9965 | https://www.rfc-editor.org/info/rfc9965/ | TLS旧版禁止・大きな証明書・プロビジョニングの適用精査未了 |

IEEEの規格本文はIEEE Get Program経由で入手する。公開概要やMIBは本文・PICSの代替ではない。[公式MIB一覧](https://1.ieee802.org/mib-modules/) は観測点の候補。ドラフトは正式規格と混ぜない。各RFC infoのUpdates/Updated by/Errataを受入前に固定・記録する。
