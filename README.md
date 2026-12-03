# RADIUS LAB

組込みLinuxゲートウェイを想定し、IEEE 802.1Xによる独立した端末認証と接続制御、端末A・B間のEnd-to-End MACsecを既存のQEMU環境で段階的に検証する。後続PhaseではEAPトンネル内の模擬Remote Attestationと、評価に基づく端末間共通CAK／CKNの配送を検証する。

現在はPhase 0（既存Level 0）のSTEP 10でCアプリの初版を実装済みで、受入は保留中。旧工程の承認履歴とLevel 0のSTEP番号はロードマップで参照できる。

- [ロードマップ](ROADMAP.md)
- [要件定義書](docs/01_requirements/requirements.md)
- [システム要求仕様](docs/02_system_requirements/requirements.md)
- [端末間保護の設計](docs/development/e2e_architecture.md)
- [検証計画](docs/development/e2e_verification_plan.md)
- [規格・技術教材](https://github.com/ririmon22/RFC)
