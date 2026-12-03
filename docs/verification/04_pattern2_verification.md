# パターン2：DevID・MKA・MACsec追加 実機検証項目
53項目。全項目未実施。根拠略号は[基準規格台帳](01_reference_standards.md)、証跡番号は[実機環境](05_physical_test_environment.md)。Uは規範語・適用条件未照合、合格の正式判定不可。記載節は照合候補を含む。IEEE原本の条項番号は未確認のため捏造しない。期待値は試験設計案であり規格の逐語引用ではない。P2はP1を包含する。

| ID | 項目 | 根拠 | 区分 | 実機試験条件 | 期待結果 | EV | 具体的な観測点（取得・照合対象） |
|---|---|---|---|---|---|---|---|
| DEV-01 | IDevID識別 | AR | U | 複数機器の製造時IDを確認 | 固有IDと機器情報が一致 | 02,07 | 製造時資格情報の証明書指紋、serialNumber等の識別情報、機器製造番号との対応台帳。証明書serialだけで機器固有性を断定しない。 |
| DEV-02 | IDevID発行元 | AR; PKI §6 | U | 製造者発行経路を確認 | 適用信頼モデルと証明書チェーンが一致 | 02,07 | IDevID発行者、製造者信頼アンカー、チェーン検証結果、製造・発行記録。 |
| DEV-03 | LDevID識別 | AR | U | 対応機器でローカル資格情報確認 | IDevIDとLDevIDの区別と結合を確認 | 02,03,07 | LDevID発行者、ローカル管理ドメイン、証明書指紋、IDevIDとの管理上の対応、鍵所有証明。 |
| DEV-04 | DevID証明書形式 | AR; PKI §4 | U | 証明書解析 | AR固有プロファイルと照合 | 02 | DER、subject/SAN等の識別子、SPKI、署名方式、拡張OIDとcritical属性。AR原文のプロファイル表と照合待ち。 |
| DEV-05 | DevID暗号方式 | AR | U | 採用suiteと対応能力の確認 | 適用版と選択プロファイルに一致 | 02,07,08 | 鍵アルゴリズム、鍵長/曲線、署名方式、機器対応能力、選択プロファイル。追補の選択有無を記録。 |
| DEV-06 | 秘密鍵保護 | AR | U | 機器の保護機能と設計を確認 | 要求された保護境界・利用制限を満たす | 07 | 鍵格納境界、非エクスポート属性、利用権限、生成/格納設計、メーカー保証範囲。外部試験のみで内部保護を証明しない。 |
| DEV-07 | デバイスとの結合 | AR | U | 別機器の公開資格情報との対照 | 秘密鍵を共有せずに別機器が同じ身元を証明できない | 05,07 | 機器固有公開鍵の指紋、正規機器の署名検証、別機器の独立資格情報の検証結果、鍵生成・格納の設計証跡。 |
| DEV-08 | DevID管理 | AR | U | 対応管理操作と能力確認 | 適用された操作と権限が規定通り | 03,06,07 | 資格情報一覧、登録/選択/削除の管理結果、操作権限、監査ログ、IDevIDとLDevIDで許される操作の差。 |
| DEV-09 | DevID認証 | AR; X | U/P | DevID資格情報を選択して認証 | 規定の資格情報による本人確認 | 02,06 | 使用したDevID証明書指紋、チェーン検証、CertificateVerify検証、EAP結果、機器IDとの対応。 |
| DEV-10 | DevID異常 | AR; PKI | U | 不正・無効資格情報の対照 | 適用条件に従い認証不成立 | 02,06 | 異常資格情報の種類、検証失敗理由、EAP結果、正対照との比較。 |
| MKA-01 | MKA開始 | X | U | 事前共有CAK/CKN等の選択方式を確認 | 設定と参加状態が対応 | 03,08 | 採用CAK方式、CKN、参加ポート、KaY状態、最初のMKPDU時刻。CAK値は保存しない。 |
| MKA-02 | MKPDU形式 | X | U | 通常MKA交換を観測 | EAPOLとMKPDUの形式が適用版に一致 | 01 | EtherType 0x888E、EAPOL Packet Type 5、Body Length、MKA version、Parameter Setの型/長さ/整列、ICV位置。 |
| MKA-03 | Basic Parameter Set | X | U | 通常交換の基本情報を解析 | SCI/MI/MN/優先度/CKN等が規定に一致 | 01 | Basic Parameter SetのMKA version、Key Server Priority、Key Server/MACsec Desired/Capability、SCI、MI、MN、Algorithm Agility、CKN。 |
| MKA-04 | 鍵素材 | X | U | 選択suiteで内部照合 | ICK/KEKの規定導出結果を確認 | 07 | 選択アルゴリズム、KDFのラベル/context/出力長、双方のICK/KEK内部一致と既知試験ベクトル照合結果。鍵値なし。 |
| MKA-05 | MKPDU完全性 | X | U | 正常・不正整合性の適合試験対照 | 有効な認証情報のみ受理 | 03,06,07 | MKPDU ICV検証結果、受理/破棄ログ、Peer状態変化。ICVが見えるだけでは検証成功としない。 |
| MKA-06 | Peer検出 | X | U | 双方参加時の交換を観測 | Potential/Live Peerの規定状態遷移 | 01,03 | Potential Peer List/Live Peer List内のMI/MN、双方の自己情報と相手リストの対応、Live状態への遷移。 |
| MKA-07 | Peer管理 | X | U | 正常維持・離脱・再参加 | Peer状態とタイマーが規定通り | 01,03,06 | MKPDU送受信間隔、MNの変化、最終受信時刻、Peer消失/再参加イベント、Liveリスト変化。 |
| MKA-08 | Key Server選出 | X | U | 優先度と同順位条件の対照 | 適用規定の選出結果と一致 | 01,03 | 各PeerのKey Server Priority、SCI、Key Serverフラグ、選出されたSCI、同順位時の原文規則との照合。 |
| MKA-09 | Key Server変更 | X | U | 選出済み参加者の離脱 | 規定の再選出と状態変更 | 01,03,06 | 離脱前後のLive Peer List、選出フラグ、Key Server SCI、SAK状態、再選出時間。残存候補がある条件を記録。 |
| MKA-10 | SAK生成 | X | U | Key Server内部状態と設計を確認 | 規定の生成・識別条件に一致、秘密値を出さない | 03,07 | Key Server役割、生成イベント、Key Identifier（MI/KN）、選択suite、SAK長、乱数生成設計。秘密値なし。 |
| MKA-11 | SAK配送 | X | U | 通常配送の観測 | 選択方式による保護配送と受信処理、内部照合一致 | 01,03,07 | Distributed SAK Parameter Set、KN、AN、Confidentiality Offset、適用suite、wrapped SAKの存在と受信側unwrap結果・内部一致。 |
| MKA-12 | SAK使用状態 | X | U | 配送後の状態を観測 | SAK UseとSA設定・使用状態が一致 | 01,03 | SAK Useのlatest/old key識別、AN、Tx/Rxフラグ、Lowest Acceptable PN、双方のSA有効状態。 |
| MKA-13 | SAK更新 | X | U | 対応する更新操作を観測 | 規定の新旧鍵切替・状態遷移 | 01,03,06 | 更新前後のKN/AN、Distributed SAKとSAK Use、旧/新Tx/Rx SA、切替時刻、旧鍵利用終了。 |
| MKA-14 | MKA異常 | X | U | CAK/CKN不一致の試験設定 | 不一致PeerとのSAK確立なし | 03,06 | 設定したCKN/CAK一致・不一致の区分、ICV検証、Live Peer状態、SAK配送受理、SA設定有無。鍵値なし。 |
| MKA-15 | MKA終了 | X | U | 参加停止・Peer離脱 | 規定の利用停止・状態遷移 | 03,06 | 最終MKPDU、Peer期限、KaY/Controlled Port状態、SA無効化、終了後の保護データ受信。 |
| MKA-16 | Controlled Port連携 | X | U | 鍵確立前後と終了を比較 | 選択した保護必須モードのポート制御 | 03,05 | MKA参加/Live/SAK使用状態、Controlled Port状態、確立前/確立後/喪失後の一般データ受信件数。 |
| MAC-01 | MACsec形式 | AE | U | 通信路でフレーム取得 | EtherType/SecTAG/Secure Data/ICVが適用形式に一致 | 01 | 通信路EtherType 0x88E5、外側MAC、SecTAG、Secure Data、選択suiteのICV長、フレーム長。FCS有無・オフロードを記録。 |
| MAC-02 | SecTAG形式 | AE + Cor1 | U | 通信路フレーム解析 | TCI/AN/SL/PN/SCIの条件付きフィールドと値が一致 | 01 | TCIのV/ES/SC/SCB/E/C、AN、SL、PN、SCフラグに応じたSCI有無、各フィールドの条件付き解釈。 |
| MAC-03 | 暗号suite | AE | U | 対応能力と選択値確認 | 適用suiteと設定が一致、任意機能を区別 | 03,08 | SecYのcipher suite、鍵長、XPN対応/選択、Confidentiality Offset、暗号化設定、機器対応能力。 |
| MAC-04 | 機密性 | AE | U/P | 暗号化選択時に端末平文と通信路を比較 | 保護部分が暗号化され受信側で正常復元 | 01,05 | 送信前平文マーカー、通信路のE/Cと保護範囲、受信復元マーカー、OutPktsEncrypted等の増分。外側MACは暗号化対象外。 |
| MAC-05 | 完全性 | AE | U | 正常と適合試験器の異常フレーム対照 | 選択検証モードで規定処理、破棄を照合 | 04,05 | 正負対照のICV検証結果、InPktsInvalid/InPktsNotValid等の適用統計増分、対向アプリ受信有無、validate設定。 |
| MAC-06 | 送信元認証 | AE | U | SA状態と受信を照合 | 対応する有効SAの認証結果に一致 | 03,05 | 送信SCIと受信SC、AN、対応SA、ICV検証結果、InPktsOK等、受信データ。端末の身元認証とは区別。 |
| MAC-07 | SC管理 | AE | U | 送受信方向の状態確認 | SCIと送受信SCの対応が規定通り | 01,03 | TxSC SCI、RxSC SCI、各方向の有効状態、通信路SCIまたは暗黙SCIとの対応。 |
| MAC-08 | SA管理 | AE | U | SAの有効化・切替を観測 | ANとSAの対応、状態が一致 | 01,03 | TxSA/RxSAのAN、active/inUse、鍵識別子、nextPN/lowestPN、対応SC。鍵の生値は取得しない。 |
| MAC-09 | 双方向保護通信 | AE | U/P | 両方向で試験データ送受信 | 各方向の保護と正常復元を独立確認 | 01,03,05 | A→B/B→Aそれぞれの送信マーカー、通信路MACsecフレーム、受信復元、方向別Tx/Rx統計。 |
| MAC-10 | PN管理 | AE | U | 同一SAの連続フレームを観測 | PN管理と一意性が適用suiteに一致 | 01,03 | 同一SCI・SA・鍵世代のPN列、nextPN、欠番/重複の区別、XPN選択時は内部拡張PN状態。下位32bitだけで判定しない。 |
| MAC-11 | リプレイ保護 | AE | U/C | 有効化した機器の適合試験対照 | 規定の重複・古いPN処理 | 04,05 | replayProtect設定、試験器の既受信/古いPNケース、InPktsLate/InPktsDelayed等、受信件数。Window条件を併記。 |
| MAC-12 | Replay Window | AE | U/C | 対応設定の境界試験 | 設定と規定に従う受信・破棄 | 04,05,08 | replayWindow値、受信側lowestPN、試験器の境界ケースID、InPktsLate/Delayed等と実受信。順序逆転の許容と重複排除を混同しない。 |
| MAC-13 | フレーム検証 | AE | U/C | 対応するValidate Framesモード比較 | 選択モードの規定処理 | 04,05,08 | validateFramesのStrict/Check/Disabled選択、正常・無効・非保護ケースの受信結果、InPktsInvalid/NotValid/Unchecked等。 |
| MAC-14 | 非保護フレーム | AE | U/C | 平文と保護データの対照 | 選択モードに従う処理、保護必須なら平文拒否 | 01,04,05 | 非保護EtherType、Controlled Portの受信結果、InPktsNoTag/InPktsUntagged等、validate設定。許可された制御フレームは一般データと別。 |
| MAC-15 | 不正SA | AE | U | 適合試験器で無効SA条件比較 | 規定の未知SCI/AN処理と統計 | 03,04,05 | 試験器の未知SCI/AN・無効SAケース、RxSC/RxSA状態、InPktsUnknownSCI/NoSCI/NotUsingSA/UnusedSA等の適用統計。 |
| MAC-16 | SAK更新連携 | AE; X | U | 鍵切替時の通信を観測 | 規定のSA移行と有効な保護通信 | 01,03,05 | MKA KN/ANとSecYの新旧SA、切替前後のPN、保護データ連番・欠落、旧SA終了時刻。 |
| MAC-17 | PN上限 | AE | U/C | 対応する境界試験機能または設計確認 | 適用suiteの上限と再利用防止を満たす | 03,07 | suiteのPN上限、nextPN/拡張PN、鍵更新または送信停止イベント、鍵世代とPNの対応。安全な境界試験機能がなければ設計証跡のみ。 |
| MAC-18 | 統計情報 | AE | U | 正負対照の前後カウンタ比較 | 対応統計の増分が実観測と一致 | 04,05 | SecY/SC/SAの統計名、方向、試験前後差、送受信連番、リセット/桁あふれ/欠測。メーカー固有名との対応表。 |
| MAC-19 | MAC Privacy Protection | AE dk-2023 | O/U | 追補を採用した対応機器で観測 | 選択機能の要求を満たす、非選択は適用外 | 01,07,08 | dk追補対応宣言、選択機能・設定、適用フレーム形式・観測点、プライバシー保護対象と非対象。原文照合待ち。 |
| INT-01 | DevIDと802.1X | 統合プロファイル | P | DevIDで認証 | 指定された資格情報による認証 | 02,06 | DevID証明書指紋と端末ID、EAP試行ID、検証結果とNAS認証状態。 |
| INT-02 | 認証とMKA | 統合プロファイル | S/P | 認証前後の参加状態比較 | 採用構成の許可条件と一致 | 01,03 | EAP結果、認可状態、MKA参加時刻、CAK方式、Live Peer状態。PSK方式とEAP由来方式を区別。 |
| INT-03 | MKAとMACsec | X/AE統合プロファイル | P | SAK配送から保護通信まで観測 | SA設定と実保護通信が対応 | 01,03,05 | MKA Distributed SAK/SAK UseのKN/AN、SecY Tx/Rx SA状態、通信路MACsecフレーム、復元データ。 |
| INT-04 | 認証失敗 | システム要求 | S | 認証拒否の対照 | 一般通信不可 | 03,05 | 認証失敗理由、Controlled Port状態、両方向一般データ送信/受信件数。 |
| INT-05 | MKA失敗 | システム要求 | S | 鍵不一致の対照 | 保護必須通信不可 | 03,05 | MKA失敗理由、Live Peer/SAK/SA状態、保護必須ポート状態、一般データ受信0。 |
| INT-06 | MACsec異常 | システム要求 | S | SA無効時の対照 | 保護必須通信不可 | 03,05 | SA無効イベント、SecY状態、破棄統計、一般データ受信0。 |
| INT-07 | 平文フォールバック防止 | システム要求 | S | 保護成立前後・喪失時に確認 | 一般データが平文で流れない | 01,05 | 保護確立前/正常時/喪失後のアクセス両側pcap、平文試験マーカー件数、保護フレーム件数、対向受信。制御フレーム除外条件を明示。 |
| INT-08 | 鍵更新時通信 | 統合プロファイル | S/P | 更新前後で通信を観測 | 保護必須条件維持、旧SAの扱いが選択仕様通り | 01,03,05 | 鍵更新時の旧/新KN/AN、Tx/Rx SA切替時刻、通信路の保護状態、連番欠落/受信、旧SA終了。 |

観測点は試験設計の具体化であり、原文未照合の要求を確定しない。カウンタ名は規格・機器の対応版で照合し、非公開・未対応の場合は判定不能または適用外の理由を残す。異常系は隔離環境の適合試験器を使用する。TLS暗号化内部・鍵導出は外側pcapだけで判定しない。
