# Phase 2 保護モードの運用初期化

`switch_controller CONFIG --protected` は専用Bridgeが作成済みで、起動時はアクセスを未収容にできる構成を前提とする。S–RはBridgeに入れない。Bridge名前とifindexを固定し、Controllerと他の管理者は当該設定への書込みを直列化する。

1. Controllerは専用の `rlab10` テーブルを排他的に作成する。既定drop・許可リース0と、ポートごとの `eapol_ingress`、入力・出力・転送チェーンを確認する。bridge preroutingの規則は各アクセスのEAPOL type 5以外をbrouteで元のポートのローカル処理へ返す。MKAとMACsecは既存の両端認可リースを用いる。
2. nftablesの適用・読戻し後、Bridgeの `group_fwd_mask` を読み、ビット3のORだけを行って再読込みする。親Bridgeへポートを接続する前にControllerの初期閉鎖表示を確認する。試験スクリプトは規則やマスクを事前設定しない。Linux bridge brouteはpreroutingのメタ式に依存する。 [Linux v6.8実装](https://github.com/torvalds/linux/blob/v6.8/net/bridge/netfilter/nft_meta_bridge.c)
3. 稼働中はBridgeのifindexとマスクを確認し、変更・欠測では終了処理へ進む。終了・初期化エラー時は許可リースを消し、マスクを復元する。起動時からビットがあれば保有権を取得せず変更しない。動作中の値がControllerの設定値以外に変更された場合は上書きを避け、異常終了を報告する。強制終了後はカーネルリースの失効に依存し、マスクの自動復元は保証されない。
4. 終了後の専用テーブルは閉鎖を維持する。停止時はアクセスをBridgeから外してから専用テーブルを運用側で撤去する。既存テーブルがあるときはアプリ起動が拒否されるため、管理者が対象を確認して回収する。実Netlink遅着や複数管理者との同時更新への完全な独立閉鎖は既存の残件。

## 実測

- 専用Switchゲストとローカルの `make all test` は終了0。ゲスト実行バイナリは SHA-256 `f12790a5857d05f8533277fd51ed62aac448b0d8e1e5f4ffd32fd9025587ad66`。採用OSSの変更・追加パッケージなし。
- `p2init01` の4VM試行では初期閉鎖、A/BのEAP-TLS成功・認可allow、両端のTX/RX SA各1、MACsec IFでのpingとアプリUDP実受信、平文不達を確認した。アクセスキャプチャの試験区間で両方向のMKA、Distributed SAKと暗号化MACsecを観測。認証用EAPOLは対向に出ず、S–RにMKA／MACsecは0件。通常終了後にマスク0x0を読み戻した。
- 代表異常は専用Switchゲストの独立名前空間で実施。元の0x10から0x18にし、通常終了で0x10へ復元。稼働中に外部から0x20に変更した別起動は終了1で、0x20を上書きしなかった。証跡は `run-07c-01/phase2-mask-representative-01.json`。
- 4VM証跡は `run-07c-01/phase1-p2init01.json` とSwitchの3リンクpcap。集計は `tests/phase1/summarize_protected.py --since-us 1796349248176378`。詳細なPCAPと試験鍵はローカル保管。

通常運用のSAK発行・更新は端末側KaYが担当する。固定版 `src/pae/ieee802_1x_kay.c` はKey Server選出、ローカル・対向のPN枯渇検知などで新SAKを要求する。通常のPN境界の実測は未実施。先行 `p2rekey01` は試験限定ビルドから上流の `ieee802_1x_kay_new_sak()` を呼び、鍵切替と連続UDPを観測した試験。通常ビルドに試験コマンドは含まれない。[先行試験](phase1_2_protected_trials.md)
