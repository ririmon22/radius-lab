# パターン1：802.1X・RADIUS 実機検証項目
39項目。全項目未実施。根拠略号は[基準規格台帳](01_reference_standards.md)、証跡番号は[実機環境](05_physical_test_environment.md)。Uは規範語・適用条件未照合、合格の正式判定不可。記載節は照合候補を含む。IEEE原本の条項番号は未確認のため捏造しない。期待値は試験設計案であり規格の逐語引用ではない。P2はP1を包含する。

| ID | 項目 | 根拠 | 区分 | 実機試験条件 | 期待結果 | EV | 具体的な観測点（取得・照合対象） |
|---|---|---|---|---|---|---|---|
| AUTH-01 | 正常認証 | ET13 §2.1.1,2.5; EAP §4 | M/R/P | 有効な双方の証明書で開始 | 保護成功通知後にEAP成功、双方の本人確認 | 01,02,06 | アクセス側のEAP Request/Response、Identity（使用時）、Type 13、RADIUS結果、端末とサーバの証明書検証結果、TLS内部の保護成功0x00と空応答、最後のEAP-Success。Start/Identityの有無だけで不合格にしない。 |
| AUTH-02 | 暗号パラメータ | ET13 §2.4; TLS §4,9 | M/P | 対応suite・group・署名方式を確認 | 選択値が提示値と採用プロファイルに一致、必須実装能力は別確認 | 01,06,08 | ClientHello/ServerHelloのsupported_versions、cipher suite、key_share、supported_groups、signature_algorithms。実際のCertificateVerify署名方式はTLS内部ログで確認。提示能力と選択値を分ける。 |
| AUTH-03 | EAP通信仕様 | EAP §4,5 | U | 通常の要求応答を観測 | Code/Identifier/Length/Typeと応答の対応が規定通り | 01 | Code 1/2/3/4、Identifier対応、Lengthと実長、Request/ResponseのType、Success/Failureの追加データなし。再送と新規要求を区別。 |
| AUTH-04 | EAPOL通信仕様 | X 本文未照合 | U | アクセスリンクを観測 | version/type/lengthが適用版の形式に一致 | 01 | EtherType 0x888E、送受信MAC、Protocol Version、Packet Type、Packet Body Length、EAP本体長。Ethernet paddingを本体に含めない。 |
| AUTH-05 | EAP-TLS断片化 | ET §2.1.5,3 | U | 通常と長い証明書チェーンで比較 | 断片のフラグ・長さ・再構成が規定通り、認証成立 | 01,06 | EAP Type 13、L/M/Sフラグ、TLS Message Length、断片ごとのIdentifier、断片ACK、再構成長とTLS処理結果。 |
| AUTH-06 | 鍵素材導出 | ET13 §2.3; EK | M | 独立した正常セッションの内部照合 | MSK/EMSK/Session-Idの規定長と同一セッション内一致、別セッションの独立性 | 07 | RFC9190 exporterラベル、context 0x0d、MSK 64 octet、EMSK 64 octet、Session-Id 65 octet。端末とEAPサーバの内部一致判定、別セッションの識別。値は保存しない。 |
| CERT-01 | 証明書形式 | PKI §4.1 | U | 証明書を解析 | 必須フィールドと署名形式が適用プロファイルに一致 | 02 | DER解析のversion、serialNumber、issuer、subject、notBefore/notAfter、SPKI、内外signatureAlgorithm、signatureValueの検証結果。 |
| CERT-02 | 証明書拡張 | PKI §4.2 | U | CA/leafの拡張を解析 | 用途・制約・critical拡張の処理が規定に一致 | 02,06 | Basic Constraints CA/pathLen、Key Usage、EKU、SAN、criticalフラグ。CAとleafの役割、未知critical拡張の検証結果。 |
| CERT-03 | 証明書パス検証 | PKI §6 | U | 信頼済み/未信頼CAを比較 | 正しいパスは成立、不正パスは拒否 | 02,06 | 信頼アンカー、各証明書のissuer/subject対応、署名検証、CA制約、パス検証の最終結果と失敗理由。 |
| CERT-04 | 秘密鍵所有証明 | TLS §4.4.3 | U | 正しい資格情報と不一致の試験資格情報を比較 | 正しい署名のみ成立 | 06,07 | CertificateVerifyのsignature scheme、署名検証結果、Finished検証結果。不一致鍵では起動時拒否かTLS段階拒否か区別。 |
| CERT-05 | 証明書有効期限 | PKI §4.1.2.5,6 | U | 有効/期限切れ/開始前の証明書を比較 | 有効期間外は認証不成立 | 02,06 | notBefore/notAfter、検証機器のUTCと時刻精度、各チェーン要素の期限判定、EAP最終結果。 |
| CERT-06 | 証明書失効 | ET13 §5.4; PKI §5,6; OCSP §2,4 | M/C | 有効/失効/情報欠落を比較 | 信頼アンカー以外の失効確認、失効済みは拒否、欠落は適用方式に従う | 02,06 | CRL issuer、署名、thisUpdate/nextUpdate、対象serial、OCSP CertID/certStatus、検証結果。信頼アンカーを除く対象ごとに確認。 |
| CERT-07 | サーバー識別 | ET §5.2,5.3; ET13 §5.3 | U/P | 期待するサーバーと異なる識別名を比較 | 採用識別ポリシーに不一致なら拒否 | 02,06,08 | 設定された期待サーバーID、証明書SAN等の採用識別子、照合結果、信頼パス結果、EAP結果。名前照合とCA検証を区別。 |
| CERT-08 | OCSP stapling | ET13 §5.4; TLS §4.4.2.1 | M/R/C | 対応能力・有効/無効応答・欠落時の別手段を確認 | 実装義務と使用推奨を分離、署名・対象・鮮度を検証 | 02,06,07 | ClientHello status_request、TLS内部CertificateEntryのstatus_request、OCSP署名者・CertID・good/revoked/unknown・thisUpdate/nextUpdate、代替失効確認経路。 |
| RAD-01 | RADIUSパケット形式 | RAD §3 | U | 正常交換を観測 | Code/Identifier/Length/Authenticatorが適用形式に一致 | 01 | UDP送受信端点、Code、Identifier、Length、16 octet Authenticator、属性Type/Length/Valueの境界。宣言長とパケット長を照合。 |
| RAD-02 | RADIUSシーケンス | RAD §4 | U | 成功・拒否を比較 | 要求/Challenge/Accept/Rejectの対応が適切 | 01,06 | Access-Request(1)、Accept(2)、Reject(3)、Challenge(11)、対応IdentifierとNAS/サーバ端点、最終EAP結果。 |
| RAD-03 | EAP搬送 | RE §3 | U | EAPOLとRADIUSを相関 | EAP-Message属性の連結結果が対応するEAPと一致 | 01 | EAP-Message(79)の出現順、連結長、連結内容と対応EAPOL内EAPの一致。EAPとRADIUSのIdentifierは別管理。 |
| RAD-04 | メッセージ認証 | RE §3 | U | 正常交換と適合試験器の不正認証対照 | 必要なMessage-Authenticatorの検証成立、不正は受理しない | 01,06,07 | Message-Authenticator(80)の有無・長さ18、検証結果、Response Authenticator検証結果、受理/破棄状態。存在だけで検証成功としない。 |
| RAD-05 | RADIUS属性 | RAD §5; RX §3 | U | NASの正常接続 | 適用属性の型・長さ・意味が一致 | 01,08 | User-Name(1)、NAS-IP-Address(4)、NAS-Port(5)、Calling-Station-Id(31)、Called-Station-Id(30)、NAS-Identifier(32)、NAS-Port-Type(61)のうち適用属性。設定との対応。 |
| RAD-06 | 認証状態保持 | RAD §5.24 | U | ChallengeのStateを観測 | 提示されたStateが対応する要求で維持される | 01 | State(24)のChallengeから対応Requestへのバイト一致、試行間の対応、サーバ側セッション判定。 |
| RAD-07 | 鍵素材搬送 | MPPE; RA; EK | U/C | 鍵搬送対応方式の正常認証 | 適用される属性と鍵の内部照合、EMSKの外部搬送なし | 01,07 | Vendor-Specific(26)、Microsoft vendor 311のMPPE Send/Recv Key属性、EAP-Key-Name(102)の適用有無、鍵長・内部一致結果。秘密値は記録しない。 |
| RAD-08 | 接続認可 | RAD §5.11; RX | C/S | Filter-Id等の選択属性で許否対照 | 属性の意味と設定ポリシーに従う | 01,03,05 | Filter-Id(11)等の受信属性、NASの適用ポリシー、ポート状態、両方向の送信/受信件数。Access-Acceptと転送許可を区別。 |
| RAD-09 | セッション制御 | RAD §5.27,5.29; RX | C | 期限と終了動作の設定対照 | 選択された属性に従う終了または再認証 | 01,03,05,06 | Session-Timeout(27)秒値、Termination-Action(29)、期限起点、実際の終了/再認証時刻、期限前後の受信件数。 |
| STATE-01 | 認証状態遷移 | X; EAP §4 | U | 成功/失敗/未認証を観測 | 役割ごとの状態遷移と認証結果が一致 | 01,03,06 | 端末・Authenticatorの状態名、EAP開始/成功/失敗イベント、Controlled Port状態、試行ID、状態変化順。 |
| STATE-02 | ポート通信制御 | X 本文未照合 | U | 未認証と認証後の実通信対照 | Controlled/Uncontrolled Portの選択モードに従う | 01,03,05 | Controlled Portの許可状態、未認証時のEAPOL受信、一般データの送信元/対向件数、認証後の正対照。選択方向を記録。 |
| STATE-03 | 認証終了 | X 本文未照合 | U | 対応機器のLogoff操作 | 規定状態へ遷移、選択ポリシー通り通信制御 | 01,03,05 | EAPOL-Logoff（対応時）、端末とNASの状態、ポート許可解除、終了前後の対向受信件数。 |
| STATE-04 | 再認証 | X 本文未照合 | U | 再認証成功/失敗の対照 | 規定状態・ポート制御に従う | 01,03,05,06 | 再認証トリガー、EAP交換、旧/新セッション識別、認証結果、再認証中と終了後のポート状態。 |
| STATE-05 | EAP異常通信 | EAP §4 | U | 適合試験器の不正形式/重複/応答欠落 | 規定の無視・再送・失敗処理、誤成功なし | 01,06 | 試験器ケースID、EAP受理/破棄/再送イベント、Identifier、再送回数・間隔、最終結果とポート状態。 |
| STATE-06 | RADIUS異常通信 | RAD §3,4; RE §3 | U | 適合試験器の不正応答/応答欠落 | 規定の破棄・再送・失敗処理、誤許可なし | 01,06 | 試験器ケースID、RADIUS受理/破棄ログ、再送回数・タイムアウト、最終EAP結果とポート状態。 |
| STATE-07 | TLS認証失敗 | ET13 §2.1.4,2.5 | U | 正対照と認証失敗の比較 | 規定のAlertとEAP結果、保護成功を誤送信しない | 01,06 | TLS内部Alertのlevel/description（適用時）、保護成功通知の有無、EAP-Failureまたは規定終了、RADIUS結果、ポート状態。 |
| STATE-08 | TLS拡張制御 | ET13 §2.1 | M | TLS1.3通信と対応能力を観測 | early dataとpost-handshake authenticationを使用しない | 01,06,07 | ClientHelloのearly_data/post_handshake_auth拡張、TLS内部のearly data受理状態とハンドシェイク後認証イベント。外側pcapで観測不能な部分は内部証跡。 |
| STATE-09 | セッション再開 | ET13 §2.1.2,2.1.3,5.7 | C/U | 再開を選択した場合の初回/再開比較 | 再開条件・認可・新鍵素材が適用規定通り | 01,06,07 | 初回/再開のPSK選択、NewSessionTicket（内部）、再開フラグ、認可・失効確認結果、鍵素材の新規導出結果、最終EAP状態。 |
| SYS-01 | 未登録機器拒否 | システム要求 | S | 有効だが未登録の証明書 | 通信不可、登録拒否を識別 | 03,05,06 | 証明書検証成功と登録DB拒否を別ログで確認、Access-Reject等の結果、ポート状態と対向受信0。 |
| SYS-02 | 接続ポリシー | システム要求 | S | 認証成功の許可/拒否対照 | 設定された認可のみ通信可能 | 03,05,06 | 適用ポリシーID、認証結果、認可結果、許可ルール読戻し、両方向の受信件数。 |
| SYS-03 | RADIUS停止復旧 | システム要求 | S | 新規と成立済みを分け停止・復旧 | 新規拒否、既存は有効期限内のみ、復旧方針通り | 01,03,05,06 | RADIUS停止/復旧時刻、待受状態、既存セッション期限、新規認証結果、期限前後と再認証前後の連続受信。 |
| SYS-04 | リンク切断復旧 | システム要求 | S | 実機リンク断・再接続 | 旧許可を無条件復元しない | 03,05,06 | 物理リンクdown/up、NAS状態、旧/新認証世代、再接続直後と再認証後の受信。 |
| SYS-05 | 経路分離 | システム要求 | S | アクセスと管理経路を同時観測 | 意図しない一般通信流出なし | 01,05 | アクセス両側と管理経路の同一試験マーカー件数、送受信端点、許可/拒否状態。 |
| SYS-06 | 障害時通信遮断 | システム要求 | S | 許可済み隔離構成の監視・制御停止 | 承認した遮断時間内に閉鎖 | 03,05,06 | 障害種別、発生時刻区間、最終対向到達時刻、遮断後送信件数/受信0、計測誤差。 |
| SYS-07 | ログ診断 | システム要求 | S | 成功/失敗/障害の試行 | 試行IDで認証・認可・受信を区別可能 | 06 | 共通試行ID、機器ID、ポート、認証/認可結果、時刻基準、欠測、送受信結果との対応。 |

観測点は試験設計の具体化であり、原文未照合の要求を確定しない。カウンタ名は規格・機器の対応版で照合し、非公開・未対応の場合は判定不能または適用外の理由を残す。異常系は隔離環境の適合試験器を使用する。TLS暗号化内部・鍵導出は外側pcapだけで判定しない。
