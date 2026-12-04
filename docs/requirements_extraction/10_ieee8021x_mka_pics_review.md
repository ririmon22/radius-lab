# IEEE 802.1X-2020 原本照合：MKA後半・PICS
出典：Google Drive 本棚/getPDF.pdf、IEEE Std 802.1X-2020。印刷p82–103、270–274（PDF頁+1）。2026-12-04確認。日本語要約と提供機能への導出。D=規定動作・説明、M=必須、R=推奨、O=任意、C=条件付き。全規範文の逐条監査ではない。原本PDFは転載しない。

| ID | 条項・印刷頁 | 規格要求・仕組み | 提供機能 | 区分・適用条件 |
|---|---|---|---|---|
| K16 | 9.4–9.4.1 p82–83 | ICKによるMKPDU整合性確認とCAK保有証明 | 鍵合意通信認証 | D、CAK非保有者に対する保護 |
| K17 | 9.4.2 p83 | MI/MNで古い・重複メッセージを排除 | 鍵合意リプレイ保護 | D |
| K18 | 9.4.2 p83 | SCI重複リスク時のMACsec送信抑止 | nonce利用安全性 | D |
| K19 | 9.4.3–4 p83–84 | Live/Potential Peer情報と鮮度管理 | 参加者発見・生存確認 | D |
| K20 | 9.4.5 p84 | 適用構成に整合するグループ宛先と個別送信元 | 鍵合意範囲管理 | M |
| K21 | 9.4.6 p84–85 | Active/Passive参加者の管理 | 通信負荷・接続開始管理 | D |
| K22 | 9.5 p85–86 | EAP直接由来pairwise CAKではAuthenticator、その他は優先度とSCIで選出 | Key Server選出 | D、最小数値が最高優先、未選出ならSAK配送なし |
| K23 | 9.5 p85–86 | Key Serverによる保護有無・suite・SAK・SA・CA統合・Group CAK・停止管理 | 鍵管理主体の責務 | D |
| K24 | 9.6 p86–87 | MACsec能力・希望を通知しKey Serverが保護使用を決定 | 保護方式の選択 | D、保護選択時に非対応参加者のCP通信不可。平文選択も規格上あり得る |
| K25 | 9.7 p87–88 | suiteと機密性offsetの選択・通知、非対応の場合SAKを導入しない | 暗号パラメータ合意 | D/C、Default GCM-AES-128、XPN offset 0 |
| K26 | 9.8 p88–89 | SAK識別子と鍵更新、PN使用限界に伴う更新 | 鍵世代・使用限界管理 | M/C、条件・更新頻度制約あり |
| K27 | 9.8 p88–89 | Live Peer加入時の新SAK配送、離脱時は配送可能 | 参加者変更時の鍵更新 | M/O/C、加入時も安定化条件あり |
| K28 | 9.8 p88–89 | 相互Live Key ServerからのみSAK受理、過去SAK再配送禁止 | 通信鍵の正当性・鮮度 | M |
| K29 | 9.8 p89 | 既受理Key ServerごとのKI/nextPN保持、最低4組、容量超過時再初期化 | SAK/nonce再利用防止 | M |
| K30 | 9.8 p89 | 非Nullの新suite選択時に新SAK配送 | 暗号方式変更時鍵更新 | M/C |
| K31 | 9.8.1–2 p89 | KDF推奨、強いRNGによる生成も可、AES Key Wrap必須 | 安全なSAK生成・配送 | R/O/M |
| K32 | 9.9 p90 | AN割当 | SA識別管理 | D |
| K33 | 9.10 p90–91 | SecYへのSC/SA設定と送受信準備状態に応じた利用開始 | 保護通信確立・切替同期 | D、初回と更新時の条件を区別 |
| K34 | 9.10.1 p91 | 最新/旧SAK状態通知、二つの受信SAKと単一送信SAK | 鍵切替時の保護継続 | D |
| K35 | 9.10 p90–91 | LPN通知による遅延保護、XPN時のSSCI管理 | 遅延保護・拡張PN管理 | C、遅延保護は選択可能 |
| K36 | 9.11 p92 | CA構成変更を上位状態へ伝達する仕組み | 接続変化検出 | D |
| K37 | 9.12 p92 | 既存CAKからGroup CAK/CKNを配送 | グループ鍵確立 | O、Key Serverの判断 |
| K38 | 9.12 p92 | 新CAKで相互生存確認まで旧参加者保持を推奨 | 鍵移行支援 | R/C |
| K39 | 9.12.1–2 p92 | 配送CAKをAES Key Wrapで保護、同一MKPDUにDistributed SAKを含めない | 共通鍵保護配送 | M/C |
| K40 | 9.13 p93 | Announcement情報のMKAによる事後確認 | ネットワーク情報認証 | M/R条件付き、情報有無・容量条件 |
| K41 | 9.14 p93–94 | PSK/EAP成功/CAK受信による参加者生成、各ポート2以上 | 鍵合意開始・複数状態管理 | M/C |
| K42 | 9.14 p94 | CAK期限切れ、EAP由来CAKで規定時間内に適切なLive Peer未認識の場合の削除 | 鍵合意資格情報失効 | M/C |
| K43 | 9.15 Table9-3 p94 | Hello 2秒、Bounded Hello 0.5秒、Life Time 6秒、Suspension Limit 120秒 | タイマー管理 | D、遮断時間のSLAではない |
| K44 | 9.16 p95–96 | enable/active/authenticated/secured/failed、Key Server、Group CA、SA状態等 | 設定・監視・診断 | D |
| K45 | 9.16 p96 | 管理者からのCAK読出し禁止、管理操作による参加者生成を無効化する能力 | 鍵保護・設定権限制御 | M |
| K46 | 9.17 p97–98 | 二参加者・追加参加者の鍵配送例 | 動作理解・設計参照 | 例示、独立必須要求ではない |
| K47 | 9.18 p98–102 | 全関連Peer対応時のMKA一時停止と既存SA維持 | 稼働中更新時の保護継続 | O/C、停止期間の遅延保護なし |
| K48 | 9.18.4 p100 | 指定条件成立時Key Serverによる停止早期終了 | 停止解除・再開管理 | M/C |
| K49 | 9.18.5–7 p100–102 | 停止時間通知、XPN使用時の上位PN通知、外部協調値の整合 | 稼働中更新の状態同期 | M/C、外部協調は任意 |
| K50 | 9.19 p102–103 | 停止・再開の例 | 運用設計参照 | 例示 |

## Annex A PICSとの対応
印刷p270–274。PICSは適合性申告用であり試験実績ではない。機能群ごとに対応を記録する。
| PICS | 機能群 | 主な適用条件 |
|---|---|---|
| A.5 | PAE、Supplicant、Authenticator、MKA、Announcement、管理、Virtual Port、PAC、YANG | PAE必須、supp/auth/mkaの一つ以上、SecY非実装時PAC |
| A.6 eapol, paeRc–Rk | EAPOL、Logon、CP、統計診断、設定、CAK導出、アドレス、保護CP上のEAPOL制限 | PAE必須、CAK導出はEAP+MKA条件付き |
| A.7 suppRa/Rb/O1/O1a | EAP Supplicant、方式制約、AR連携 | Supplicant選択時必須、AR連携は選択 |
| A.8 authRa/Rb/Rc/Oa/O1/O1a | Authenticator、再認証設定、診断、AR連携 | Authenticator選択時必須、診断・ARは選択 |
| A.9 mkaV/Ra–Rg | MKA版、複数instance、参加者、Group CAK受信、MKPDU、128bit、鍵開示制限 | MKA選択時必須 |
| A.9 mkaO1 | 256bit CAK | Clause 5.11 aでは任意、PICS表はmka:Mと記載。矛盾候補、訂正確認まで判定保留 |
| A.9 mkaO2/O2a | PSKとCAK Cache設定 | PSK選択時必須 |
| A.9 mkaO3/O3a–c | Group CA Key Server、EAP/PSKによるGroup CAK配送 | Group CA Key Server選択・対応方式に依存 |
| A.9 mkaO4/O4a–f | CAK Cache、寿命、関連情報、配送/キャッシュ制限 | PSK選択時キャッシュ必須、ほか条件依存 |
| A.9 mkaO5/O5a–d/O6/O6a | 稼働中更新・停止・XPN・外部協調 | 稼働中更新選択時の必須機能、外部協調任意 |
| A.10–11 | Announcement送受信・選択・レート制限 | 選択時条件付き必須 |
| A.12 mgtM1 | SNMPv3以上 | SNMP管理選択時 |
| A.13 vpRa–Rg | Virtual Portの数、SecY、MKA、生成、EAP同時数、Bridge | Virtual Port選択時、Supplicant併用禁止はClause 5.12優先照合 |
| A.14 pacRa | PACのCP/UP | PAC実装時 |
| A.15 yangRa–Rc | YANGによる設定・状態取得 | YANG選択時 |

## 原本上の照合残件・差分候補
- A.9 mkaRbは最小数の記載を求めるが5.10 bは最大数。両者の違いを訂正版で確認する。
- A.9 mkaO1の256bit CAK区分は5.11 aと不一致候補。
- A.6 paeRhの参照先、A.8 authRa/Rbの参照先、A.13 vpReの禁止項目の回答欄は本文との照合が必要。
- 9.18.2–3の全段落、9.19後続例、Annex A.1–A.4および全PICS行の逐条確認は残る。802.1X訂正版未取得。Clause 6/8/11/12の詳細も別途確認。
- 原本の表現を勝手に修正せず不一致候補として保持する。既存実装・検証仕様は変更しない。
