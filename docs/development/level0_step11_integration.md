# Phase 0 STEP 11 統合検証

ユーザーレビューでSTEP 11は条件付き終了。試験判定と残件は[STEP 12最終評価](level0_step12_final_evaluation.md)へ引き継いだ。

STEP 10はユーザーレビューで実装工程として条件付き合格。基準は `e3ff95c`。STEP 11は既存4VMとLinux Bridge＋nftables、FreeRADIUS 3.2.11＋限定改修、承認済みのEAP-TLS 1.3プロファイルを使用する。**STEP 11の総合合格とSTEP 12への移行は保留。** 成立済み通信の停止・期限・リンクについては[追加統合検証](level0_step11_continuity.md)を参照。

## 判定方法

[STEP 06の試験仕様](level0_step06_test_specification.md)のP1/P2、I0/I1/I2、E1〜E4、R0〜R2、反復回数と合格条件を適用する。表の「部分確認」は観測済みのサブケースを示す。ケース全体は未実施の入力や反復を残す場合に保留とし、測定欠測は判定不能とする。旧診断コードの証跡は同じ構成要素の根拠として使用する。製品用アプリの統合試験とは区別する。平文の試験データはPhase 0の転送強制を検証するためのもので、MACsecの保護要件は後続Phaseの対象。

| 試験ID・要求ID | 実施条件・期待結果 | 実測・判定 | 証跡 |
|---|---|---|---|
| CONFIG-01 · CON-01・02、SEC-04 | 固定版、署名・ハッシュ、実リンク先、異常配布物を照合 | 既存の版検証とゲストビルドを再利用。最終構成の全ロール照合・不一致fixtureは未実施。保留 | [07-B](level0_step07_environment_build.md)、[10](level0_step10_final_acceptance.md) |
| NET-01 · CON-01・02・05、L0-T11 | 隔離4VM、KVM・シリアル・3リンク・保存復元、復元後初期drop | 07-Aで基盤動作・復元済み。製品構成の復元後初期dropは未実施。保留 | [07-A](level0_step07_environment_build.md) |
| NET-02 · NET-05、FUNC-06、L0-T07・09 | QMP操作と実stream断を別々に実施し、監視断や再接続で旧許可を再投入しない | 09でQMP操作とcarrier 0→1、遮断を確認。実stream断でcarrierが維持される場合の製品連携は未実施。保留 | [07-A](level0_step07_environment_build.md)、[09](level0_step09_datapath_poc.md) |
| NET-03 · NET-01、L0-T11 | 開始前後・復元・長時間の時計差と区間を採取 | 08の前後の上限は約113.2／112.9 ms。今回の3試行は上限1372.8〜1378.9 ms。長時間のドリフトは未実施。時刻差に依存する短い順序の判定は保留 | [08](level0_step08_eap_tls_demonstration.md) |
| UNIT-01 · FUNC-06、L0-T09 | I2で不正設定・操作・古い認証状態を拒否 | 10の単体試験を再利用。全操作競合・遅着STATUSは未実施。保留 | [10進捗](level0_step10_acceptance_progress.md) |
| UNIT-02 · FUNC-04、SEC-01、L0-T10 | I2で旧応答・逆順・片方向失敗が許可にならない | 世代・期限・旧NAS識別子の単体観測を再利用。遅着ACK・片方向部分適用は未実施。保留 | [10連携](level0_step10_admission_integration.md) |
| UNIT-03 · FUNC-06・07、SEC-05 | I2で子・fd・部分行・ログ更新と欠測を評価 | 子停止と結果分類の単体観測を再利用。全障害・欠測は未実施。保留 | [10進捗](level0_step10_acceptance_progress.md) |
| TLS-01 · FUNC-01・02、SEC-01・03、TLS13-01〜02 | 正規A/B、独立セッション、TLS 1.3、指定suite・group・署名、保護成功、空応答 | 07-C/08で0x0304・0x1301・0x0017、保護成功と空応答、異なる初回Stateを観測。暗号化された署名方式の独立採取は未実施。保留 | [07-C](level0_step07c_radius_feasibility.md)、[08](level0_step08_eap_tls_demonstration.md) |
| TLS-02 · SEC-01、ABN-01、L0-T02・03 | 未信頼CA・名前不一致で拒否、転送なし | 08で両異常のAccess-Reject/EAP-Failure。各fixtureと製品転送の同時観測は未実施。保留 | [08](level0_step08_eap_tls_demonstration.md) |
| TLS-03 · SEC-01・03、ABN-01 | 有効な失効情報を用意し期限切れ証明書を拒否 | 07-C/08で端末・サーバーとも期限切れ拒否。製品データパスの同時観測は未実施。保留 | [08](level0_step08_eap_tls_demonstration.md) |
| TLS-04 · SEC-03、ABN-04、ACC-04 | CRL掲載・欠測・期限切れとrevoked応答を区別し拒否 | 08で認証拒否を観測。成立後失効の反映、製品転送との照合、複数対象の検証は未実施。保留 | [08](level0_step08_eap_tls_demonstration.md) |
| TLS-05 · FUNC-03、SEC-01、ABN-02 | 正規未登録を拒否し認証と登録判定を区別、対向転送なし | 08で正規A成功・未登録Bは証明書検証後に登録拒否。拒否時の保護fatal alertと同一試行の製品転送は未実施。保留。10の認可denyは異なる条件 | [08](level0_step08_eap_tls_demonstration.md)、[10連携](level0_step10_admission_integration.md) |
| TLS-06 · SEC-01、TLS13-05 | TLS 1.2だけを提示する故障対向で合意せず新規許可なし | 08でTLS 1.3限定サーバーが版不一致を拒否。製品転送との同時観測は未実施。保留 | [08](level0_step08_eap_tls_demonstration.md) |
| TLS-07 · SEC-03、TLS13-03、RFC 9190 §5.4 | 有効stapleの対照と欠落・期限切れ・不正署名・結合不正の拒否 | 07-C/08で拒否と応答差替による認証復旧を確認。製品転送との同時観測と自動更新運用は未実施。保留 | [07-C](level0_step07c_radius_feasibility.md)、[08](level0_step08_eap_tls_demonstration.md) |
| TLS-08 · FUNC-02・06、SEC-04、TLS13-04 | 成功時の鍵導出・属性を確認し鍵値を収集しない | MPPE照合、内部EMSKの存在と応答前除去を継承。有線NASからのEAP-Key-Name照合は未実施。保留 | [08](level0_step08_eap_tls_demonstration.md) |
| SW-01 · SEC-01、SYS-002の部分、L0-T04〜06 | I0から未認証・片側・両側を比較。両側の現行許可時だけ通過 | 09の両方向データと10の製品正対照、独立認可拒否を継承。STEP 11追加試行は下記。全条件の製品反復は保留 | [09](level0_step09_datapath_poc.md)、[10連携](level0_step10_admission_integration.md) |
| SW-02 · SEC-01・06、ABN-05〜07、L0-T08 | I0の停止中新規と再起動、I1の成立済み期限前後を分けて比較 | I0の停止・復旧を3試行、I1の通常期限前後を追加で1試行観測。残ケースと反復は保留 | 下記、[追加実測](level0_step11_continuity.md) |
| SW-03 · FUNC-04、L0-T07・10 | I1、Controller・OSSの個別停止、連続送信と復旧 | 09でカーネル期限による閉鎖を観測。10でhostapd停止後の対向不達。Controller強制停止の連続測定は追加資料。全停止種別・復旧は保留 | [09](level0_step09_datapath_poc.md)、[10](level0_step10_final_acceptance.md) |
| SW-04 · SEC-01、L0-T10 | 古い書込み、古い応答、接続断を独立注入。応答不明でも閉鎖を確認 | 09の旧認可入力拒否と10の単体フェンスを継承。実Netlink遅着・独立閉鎖は未実施。保留 | [09](level0_step09_datapath_poc.md)、[10連携](level0_step10_admission_integration.md) |
| SW-05 · FUNC-04、L0-T04〜07・10・11 | 方式別overlayと共通fixture | Linux Bridgeの証跡を継承。OVS Kernel Datapath保留により比較は未実施 | [09](level0_step09_datapath_poc.md) |
| SW-06 · SEC-01・06、ABN-06、OPEN-04 | I1、300 sと短縮30 s、連続送信、停止併発 | 10で30 sの期限後に実不達。通常300 sのRADIUS停止併発と期限境界を追加で1試行観測。残ケースは保留 | [10連携](level0_step10_admission_integration.md)、[追加実測](level0_step11_continuity.md) |
| SW-07 · CON-05、THR-02、SYS-002の部分、L0-T11 | I0・片側、ARP・IPv6・タグ付き等と管理経路 | 09で各条件16マーカー、対向とS–Rは0。製品構成の全入力再照合は未実施。保留 | [09](level0_step09_datapath_poc.md) |
| SW-08 · L0-T07・09、FUNC-06 | 起動・LOGOFF・carrier喪失・実stream断を区別 | 10で明示操作とLOGOFF後の双方向遮断、09と今回の製品試行でQMP carrier断と復帰後遮断を確認。実stream断とソフトウェア検出遅延は未実施。保留 | [09](level0_step09_datapath_poc.md)、[10](level0_step10_final_acceptance.md) |

## STEP 10からの引継ぎ

| 実装不足 | 対応する統合試験の残件 |
|---|---|
| Supplicant・Switchが所有するOSS子の監督、RADIUSのアプリ内リスナー照合 | SW-02/03の子異常終了、期限までの既存通信、復旧・再認証 |
| 要求ID・複合世代、制御接続／Netlinkの非同期化、応答不明時の独立閉鎖、ルール式・競合の完全照合 | SW-03/04/06の連続送信、遅着操作・応答の個別注入、通常の300 s期限 |
| A/Bを含む認証単位の構造化ログ相関と欠測通知、仮想stream専用監視 | NET-02/03、SW-08の実切断・再接続、時計差、イベント順序と実遮断 |
| 最終配備台帳、失効情報の更新・監視、RFC 9190と限定改修の残件 | CONFIG-01、TLS-01〜08の不足証跡、保存復元・運用障害 |

## 製品構成での追加実測 · SW-01／SW-02

専用 `run-07c-01`、製品用Cアプリ3種、wpa_supplicant 2.12、hostapd 2.12.1＋NAS観測パッチ、FreeRADIUS 3.2.11＋STEP 07-C限定改修で実施。既存の30秒の端末認証試行期限と300秒のNAS期限を使用した。3試行（`s11recover01`〜`s11recover03`）を実施し、各試行で同じ結果を得た。合成データは既存STEP 09のUDP/49009マーカーとICMPの疎通確認。UDP/40000・10 ms間隔の連続測定は追加統合検証に記録する。長期稼働ゲストの時計差が暫定100 msを超えたため、各VMのUTCを用いた短時間の順序・遅延判定は行わない。マーカー、カウンタ読戻し、メニュー結果で事象を結び付けた。

| 観測点 | 実施条件・期待結果 | 実測結果とサブケース判定 |
|---|---|---|
| SW-01 · Bのみ | A idle、Bだけ明示開始。片側認可では転送閉鎖 | A未認証、B認証成功・認可allow。両方向ping受信0、両転送カウンタ増加0、対向マーカー0。確認済み |
| SW-02 · 停止中の新規 | Bも停止し初期閉鎖を確認。専用RADIUS子を停止しUDP/1812消失後にAを開始。接続の判定不能とポリシー拒否を区別 | Aは `requested` の後に `unknown`。RADIUSの登録拒否増分0。両方向ping受信0、転送増加0、対向マーカー0。確認済み |
| SW-02 · 再起動直後 | RADIUSの準備表示とUDP/1812復帰を確認。端末は未再認証 | 両方向ping受信0、転送増加0、対向マーカー0。確認済み |
| SW-02 · 明示再認証 | A/Bを開始し、双方の新世代の認証・認可・読戻しを確認 | 双方allow・転送適用。両方向ping各1受信、一般転送カウンタ各4増加、対向マーカー各1。確認済み |

RADIUS経路ではこれらの一般通信用マーカーは全ケース0件。終了時に両端を停止し、転送閉鎖、専用RADIUSリスナーの消失、試行の後処理を確認した。R0に従って試験用プロセス・専用ルールを片付け、使用ISOを元に戻した。証跡は隔離実行ディレクトリ下の `step11-s11recover*.json` とSwitchの3リンクpcap。秘密・生pcapはGitに含めない。

実行は、既存の製品用ロールISO・バイナリを[STEP 10手順](level0_step10_final_acceptance.md)に従って準備し、`python3 -B tests/step11/integration_trial.py RUN LABEL` を一意のラベルで実行する。既存の診断マーカー解析を再利用した `python3 -B tests/step11/verify_integration.py RUN LABEL...` は、送信元・対向・管理リンクのマーカー数、両方向のping結果、カウンタ増分を照合し、試験前後のVM間時刻差上限を表示する。

STEP 11全体の再判定には、P2の残存証跡、実stream断・Netlink遅着時の独立閉鎖、I1の同条件反復・製品端末単体の300秒境界、製品構成での復元・ログ相関を揃える必要がある。実施条件が揃うまで該当ケースは保留とする。
