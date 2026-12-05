# ロードマップ

## 旧工程の承認履歴

| Phase | 工程 | 状態 |
|---|---|---|
| 01 | 要件定義 | 完了。STEP 01〜17のレビューを終え、2026-11-29に完了承認済み |
| 02 | システム要求仕様 | STEP 01（一般通信の許可・遮断）完了 |
| 03 | 保護対象資産・脅威分析 | 未着手 |
| 04 | セキュリティ要求の具体化 | 未着手 |
| 05 | 実現方式の洗い出し | 未着手 |
| 06 | 方式比較・選定 | 未着手 |
| 07 | システムアーキテクチャ設計 | 未着手 |
| 08 | 基本設計 | 未着手 |
| 09 | 詳細設計 | 未着手 |
| 10 | 仮想環境設計 | 未着手 |
| 11 | 環境構築 | 未着手 |
| 12 | 実装 | 未着手 |
| 13 | 単体検証 | 未着手 |
| 14 | 統合検証 | 未着手 |
| 15 | セキュリティ検証 | 未着手 |
| 16 | エビデンス整理・最終評価 | 未着手 |

Phase 02への移行条件は、STEP 17の理解度確認、合意済みの文書の登録、未決事項の記録、およびユーザーによるPhase 01完了の明示承認。

## 開発Phase 0〜6

旧工程番号01〜16とLevel 0のSTEP 01〜12は履歴・追跡用に維持する。以下のPhase番号は開発順序を示す。

| Phase | 対象 | 着手・完了条件 | 状態 |
|---|---|---|---|
| 0 | 既存Level 0。IEEE 802.1X、RADIUS/UDP、EAP-TLS 1.3、相互X.509、接続ポリシー、許可・拒否、状態管理 | STEP 12でPhase 0を評価し、次Phaseは明示承認後 | 07-C・08・09条件付き合格。FreeRADIUS 3.2.11＋限定改修を仮採用。Linux Bridge＋nftablesのC実装をSTEP 10条件付き合格。STEP 11条件付き終了。STEP 12評価作成、Phase 0完了承認・Phase 1移行保留 |
| 1 | A・B間MKA。事前共有CAK／CKN、Peer検出、Key Server選出、ICK／KEK導出、SAK配送、SA設定 | Phase 0レビュー後。認証用EAPOLとの共存を確認 | 実装済み。事前共有CAK／CKNによる別VM間MKAと有線EAPの共存を4VMで実測。鍵不一致、タイムアウト、アクセス断後の再同期は正式検証の残件。[実測](docs/development/phase1_2_protected_trials.md) |
| 2 | Linux Kernel MACsec。A・Bで終端、Switchは暗号文を透過転送 | Phase 1のMKAが成立。双方向通信、SAK更新、リプレイ防止、平文の遮断を確認 | 実装済み。双方向ping・UDP、暗号化フレーム、平文遮断、試験用SAK切替の通信継続を4VMで実測。通常更新とSV-05の完全性・リプレイ異常は正式検証の残件。[実測](docs/development/phase1_2_protected_trials.md) · [運用初期化](docs/development/phase2_operational_init.md) |
| 3 | TLSトンネル型EAP。TEAP等の固定ソースを比較し、追加メッセージとEAP結果の連携を設計 | Phase 2レビュー後。標準仕様と独自拡張を明示し、TLS 1.3構成を実測 | 固定版2.12／3.2.11と専用OpenSSLで修正版の4VM正常・代表異常が合格。断片・再送の網羅検証は残件。[実測状況](docs/development/phase3_teap13_integration.md) |
| 4 | 最終EAP成功前のRemote Attestation。署名済み模擬EvidenceとReference Valueで評価 | Phase 3のトンネルと成功ゲートが成立。不合格・判定不能で接続を拒否 | 実験EAP Type 255を固定版両OSSへ統合。4VMで両端合格・片側不一致を実測。正式配備の拡張識別子と再送の網羅検証は残件。[実装状況](docs/development/phase4_evidence_exchange.md) |
| 5 | 健全性評価済みA・Bへの共通CAK／CKN配送とMKAへの登録 | Phase 1〜4の結果を再利用。受領確認、鍵更新・破棄、旧鍵・片側更新時の遮断を確認 | 固定版で配送を統合し、4VMで配送鍵による双方向MACsec、片側ACK未完了の遮断を実測。製品Switchの状態通知と独立リース、RADIUS周期回収、無応答試験は残件。[実装状況](docs/development/phase5_delivery.md) |
| 6 | I-O DATA BSH-G08MBを第一候補とした実機統合 | 認証、各EAP方式、MKA転送、MACsec転送、ポート制御の同時成立を実機で確認 | 実機試験の機材・観測点を整理済み。実機未測定。[準備](docs/development/phase5_delivery.md#phase-6の準備) |

[Phase 0の既存STEP計画](docs/development/level0_codex_plan.md) · [構成、再利用、残作業](docs/development/e2e_architecture.md) · [検証計画](docs/development/e2e_verification_plan.md)

[STEP 08のEAP-TLS実証・試験対応表](docs/development/level0_step08_eap_tls_demonstration.md)

[STEP 09の転送制御PoC・試験結果](docs/development/level0_step09_datapath_poc.md)

[STEP 10の実装完成度・受入残作業](docs/development/level0_step10_implementation_review.md)

[STEP 10受入対応の実装・検証](docs/development/level0_step10_acceptance_progress.md)

[STEP 10認証・認可・NAS期限の連携と受入残件](docs/development/level0_step10_admission_integration.md)

[STEP 10最終受入の確認と製品アプリの4VM試験](docs/development/level0_step10_final_acceptance.md)

[STEP 11統合検証と試験ID別の実績](docs/development/level0_step11_integration.md)

[STEP 12 Phase 0最終評価](docs/development/level0_step12_final_evaluation.md)

Phase 5の接続中再確認は状態管理の単体確認まで完了。TEAP接続、認証済み許可通知、4VMの遮断・再開試験は継続事項。詳細は [作業記録](docs/development/phase5_periodic_recheck.md) を参照。
