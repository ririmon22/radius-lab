# RADIUS LAB

組込みLinuxゲートウェイを想定し、IEEE 802.1Xによる独立した端末認証と接続制御、端末A・B間のEnd-to-End MACsecを既存のQEMU環境で段階的に検証する。後続PhaseではEAPトンネル内の模擬Remote Attestationと、評価に基づく端末間共通CAK／CKNの配送を検証する。

現在はPhase 0（既存Level 0）のSTEP 12最終評価。STEP 11は条件付き終了し、Phase 0完了承認とPhase 1移行はレビュー待ち。実測と残件は[最終評価](docs/development/level0_step12_final_evaluation.md)を参照。

- [ロードマップ](ROADMAP.md)
- [要件定義書](docs/01_requirements/requirements.md)
- [システム要求仕様](docs/02_system_requirements/requirements.md)
- [端末間保護の設計](docs/development/e2e_architecture.md)
- [検証計画](docs/development/e2e_verification_plan.md)
- [規格・技術教材](https://github.com/ririmon22/RFC)
