# Level 0 STEP 06 — ソフトウェア詳細設計

> 本書はPhase 0の詳細設計。後続PhaseのIFや状態は[端末間保護の設計](e2e_architecture.md)から個別に詳細化する。STEP 10初版の実装差分、既存試験の範囲と受入残作業は[STEP 10完成度の確認](level0_step10_implementation_review.md)を参照。

状態は詳細設計の契約案。STEP 05とTLS 1.3方針は承認済み。STEP 09の条件付き合格によりLinux Bridge＋nftablesをPhase 0の先行実装方式とする。OVS＋OpenFlowは比較候補として維持する。 [基本設計](level0_step04_system_design.md) · [ソフトウェア基本設計](level0_step05_software_design.md) · [ビルド仕様](level0_build_specification.md) · [試験仕様](level0_step06_test_specification.md)

## 1. 共通型・API規約

以下は型名とフィールド候補。論理IDは設定から解決し、実ポート番号を端末識別子として扱わない。

| 型 | フィールド・値 |
|---|---|
| `Rc` | `OK=0`, `PENDING=1`, `AGAIN=2`, `INVALID=-1`, `IO=-2`, `TIMEOUT=-3`, `STALE=-4`, `UNKNOWN=-5`, `UNSUPPORTED=-6`。内部errno・プロトコルエラーは診断に保存し、公開結果はこの列挙に変換する。 |
| `MonoMs` / `RequestId` | `uint64_t`。前者は同一VMの単調時計のミリ秒、後者はプロセス起動世代内の単調増加番号。整数加算・変換を検証し、枯渇時は閉鎖して再初期化。 |
| `Generation` | `uint64_t boot, backend, port, auth`。一つでも変われば以前の結果に対する権限を失う。再起動でbootの識別にはOSのブートIDに加えプロセス起動識別子を使い、過去の実ルールは起動時に削除する。 |
| `Phase` / `PolicyResult` | 身元確認は `IDLE, RUNNING, VERIFIED, FAILED, UNKNOWN`。認可は `PENDING, ALLOW, DENY, EXPIRED, UNKNOWN`。端末のEAP結果は独立した `IDLE, REQUESTED, RUNNING, SUCCESS, FAIL, UNKNOWN`。 |
| `ForwardState` / `ProbeResult` | 各方向の `CLOSED_UNVERIFIED, CLOSED, APPLYING, OPEN, FAILED, UNKNOWN`。通信結果は `NOT_RUN, RECEIVED, NOT_RECEIVED, INCONCLUSIVE`。ルールの読戻しと実受信の判定を分離。 |
| `Event` | `kind`（操作／OSS応答／リンク／子終了／期限／停止）、`RequestId id`、`Generation gen`、`MonoMs observed`、`Rc rc`、型付きpayload。渡す構造体は整数・固定長データをコピー。 |
| `AppConfig` | `Role`（SUPPLICANT／SWITCH／RADIUS）、ノードID、試行ID、役割別設定。文字列はNUL込みの最大長を持つ。パスを連結して任意コマンドに渡さない。 |
| `Session` / `PortBinding` | セッションは `Generation`、MAC6バイト、状態、証跡参照、期限、観測時刻。ポートは論理A/B、IF名、ifindexまたはofport、キャリアと対応世代。 |
| `PolicyPlan` / `DatapathView` | A/Bの世代、各方向の `allow`、`not_after`、`request_id`。読戻しは実ルール識別子、適用状態、単調観測時刻、各方向のパケット・バイト数。 |
| `ProbeRun` / `RadiusResult` | 試験run ID、方向、連番、実送受信と期限。RADIUSレコードは子の起動世代・NAS情報・同一試行の診断参照・認証／認可・応答・時刻。鍵を保持しない。 |

型を省略せず示すため、表の `f(args) → Rc` は `Rc f(args)` を表す。入力ポインタは呼出中のみ借用し、非同期処理には値をコピー。出力は呼出元所有で `OK` 時に有効。 `PENDING` は要求が投入された状態で、完了値は同じIDのイベントで返る。保留操作は完了時・期限切れ・世代無効化時のいずれか最初の事象で論理的に完了し、以降の応答は実状態再同期の手掛かりに限る。 `EAGAIN` は所定回数だけ再待機し、期限を越えれば `TIMEOUT`。初期化失敗時は取得済み分だけ逆順に解放。close系は未初期化と二重解放を無害に扱う。試験中のOS時刻変更で単調時計期限を伸ばさない。 [timerfd](https://man7.org/linux/man-pages/man2/timerfd_create.2.html) · [STEP 05時間管理](level0_step05_software_design.md)

## 2. 共通ソースの関数契約

| ファイル | 主要関数と戻り値 | 処理・異常・所有権 |
|---|---|---|
| `common/config.c` | `cfg_load(const char *path, Role role, AppConfig *out) → Rc`、`cfg_validate(const AppConfig *cfg) → Rc` | 各mainから呼ぶ。ファイルを読みキーごとの型・範囲、必須キー、重複、パス・ポート対応を検査。最大行長1024、設定64 KiB候補。未知・重複はINVALID。ファイルは関数で閉じ、構造体は呼出元所有。 |
| `common/event_loop.c` | `loop_init(Loop *l) → Rc`、`loop_watch(Loop *l, int fd, uint32_t mask, EventKind k) → Rc`、`loop_unwatch(Loop *l, int fd) → void`、`loop_wait(Loop *l, MonoMs deadline, Event *out) → Rc`、`loop_close(Loop *l) → void` | 各mainが所有。poll、timerfd、signalfdを使用。監視先fdは借用し、close前に解除。期限・停止・失効を優先。登録時に設定したバッチ上限（候補32件）で処理を区切る。shutdown・失効・期限は通常キュー満杯時でも専用フラグとtimerfdで処理する。ループ自身が作成したfdだけを解放。 |
| `common/log.c` | `log_open(Log *l, const char *path) → Rc`、`log_event(Log *l, const Event *e) → Rc`、`log_close(Log *l) → void` | 各main所有の専用出力。固定スキーマ、文字列エスケープ、許可フィールドのみに限定。書込みブロックや容量不足時は有界キューと欠測で扱い、Switchでは診断不能が監視条件に触れたら更新を止める。書込分離が必要な場合は試行ごとの専用sinkを比較。 |
| `common/child.c` | `child_spawn(Child *c, const char *path, char *const argv[]) → Rc`、`child_poll(Child *c, int *status) → Rc`、`child_stop(Child *c, MonoMs deadline) → Rc` | `posix_spawn` で前景子を起動。 `waitpid(pid, &status, WNOHANG)` の0はPENDING。SIGTERM後も同じ子を回収し、期限超過時は承認済み方針で当該子だけ強制回収。PIDを回収したら無効化し再使用しない。 |
| `common/hostap_ctrl.c` | `ctrl_start(Ctrl *c, const char *path, uint64_t gen) → Rc`、`ctrl_submit(Ctrl *c, const CtrlReq *r) → Rc`、`ctrl_read(Ctrl *c, Event *out) → Rc`、`ctrl_stop(Ctrl *c, MonoMs deadline) → Rc` | wpa_ctrlのopen・attach・request・recv・get_fd・closeを使用。 `CtrlReq` はID、接続世代、期限、許可されたコマンドと長さ。要求口と接続処理はワーカー所有。attach済み監視口は所有権移譲後にループで読む。結果はeventfdで通知。タイムアウト、FAIL、切断、切詰めを区別し、その場で許可しない。 |

イベントループのスレッドだけがアプリの状態を更新する。ワーカーとの間は専用の有界FIFOとmutex、eventfdで値を受け渡す。候補は接続あたり実行1件＋待ち1件。ロックを保持したままOSS API、ログ書込み、joinを行わない。ループ側は応答期限を独立に満了させ、期限切れ完了を棄却する。終了時は新規投入を止め、ワーカーの終了を待ってからそのfdとメモリを破棄し、予算を越える場合は閉鎖・欠測を記録しプロセス全体の終了方針に従う。シグナルはスレッド生成前にマスクし、fd継承を必要分に限定。 [wpa_ctrl公式API](https://w1.fi/wpa_supplicant/devel/wpa__ctrl_8h.html) · [POSIX spawn](https://pubs.opengroup.org/onlinepubs/9799919799/functions/posix_spawn.html) · [eventfd](https://man7.org/linux/man-pages/man2/eventfd.2.html)

## 3. Supplicant A/B

同一ソース・バイナリを設定で分ける。 `SuppCtx` は `AppConfig, Loop, Child, Ctrl, Session, ProbeRun, Log` を所有。 `MenuInput` は列挙（STATUS／START／STOP／PROBE／QUIT）と任意の連番。TLS・証明書はwpa_supplicantに任せる。

| ファイル | 関数・引数・戻り値 | 呼出と処理・異常 |
|---|---|---|
| `supplicant/main.c` | `main(int argc, char **argv) → int`、`supp_init(SuppCtx *ctx, const AppConfig *cfg) → Rc`、`supp_dispatch(SuppCtx *ctx, const Event *e) → Rc`、`supp_shutdown(SuppCtx *ctx, MonoMs deadline) → Rc` | config→loop/log→専用wpa_supplicant→ctrl→session。起動中はリンク隔離を確認。通常終了0、設定不正2、起動・終了異常1候補。終了時はprobe停止→LOGOFF/状態確認→要求受付停止→専用子回収→ワーカー・ctrl/loop/log解放。 |
| `supplicant/menu.c` | `supp_menu_parse(const char *line, size_t len, MenuInput *out) → Rc`、`supp_menu_render(const SuppCtx *ctx, int out_fd) → Rc` | ループから呼ぶ。stdinは借用、行上限を超えた入力は破棄しINVALID。表示は受理、認証結果、試行受信を区別。stdoutが遅い場合は表示を制限する。 |
| `supplicant/session.c` | `supp_request(Session *s, Ctrl *c, MenuInput input, MonoMs now, RequestId *id) → Rc`、`supp_on_ctrl(Session *s, const Event *e, MonoMs now) → Rc`、`supp_on_deadline(Session *s, MonoMs now) → Rc` | LOGON／LOGOFF／STATUSをctrlへ投入。LOGONのOKではREQUESTED止まり。EAPイベントとSTATUSが現行世代で一致するときだけ成功。30 s候補で不明を確定し再同期。停止・切断でprobeを即時停止。 |
| `supplicant/probe.c` | `probe_open(ProbeRun *p, const AppConfig *cfg) → Rc`、`probe_send(ProbeRun *p, uint32_t seq, MonoMs deadline) → Rc`、`probe_receive(ProbeRun *p, Event *out) → Rc`、`probe_close(ProbeRun *p) → void` | UDP非ブロッキングSocketを所有。要求20 B以上の固定形式案はマジック・版・方向・試行参照・連番をネットワークバイト順で検証。実受信でのみ成功。旧試行や不正長は破棄。試験送信は専用試験器でも生成し、閉鎖の立証を端末メニューに依存させない。 |

[公式hostap配布・ctrl_iface](https://w1.fi/releases/) · [認証コマンドの確認](level0_step03_authentication_oss.md) · [TLS 1.3設定](level0_step03_tls13_profile.md)

## 4. Switch Controller

`SwitchCtx` が主ループ、専用hostapd子2つ、各制御口、 `PortBinding[2]`、`Session[2]`、バックエンド、保留操作を所有。 `DpOps` は下表の契約を方式別に提供する。認証観測と転送変更を別モジュールとし、RADIUS診断ログやMAC単独で許可を作らない。

| ファイル | 関数・引数・戻り値 | 呼出と処理・異常 |
|---|---|---|
| `switch/main.c` | `main(int argc, char **argv) → int`、`sw_init(SwitchCtx *s, const AppConfig *cfg) → Rc`、`sw_dispatch(SwitchCtx *s, const Event *e, MonoMs now) → Rc`、`sw_shutdown(SwitchCtx *s, MonoMs deadline) → Rc` | config→方式・ポート確定→初期dropと旧世代許可の実確認→hostapd起動→監視。失敗時はアクセス隔離を維持。停止時は許可受付停止、両方向の閉鎖確認、hostapd子とソケット回収。失敗は終了コード1候補。 |
| `switch/menu.c` | `sw_menu_parse(const char *line, size_t len, MenuInput *out) → Rc`、`sw_menu_render(const SwitchCtx *s, int out_fd) → Rc` | ステータス・統計・全閉鎖・閉鎖からの再同期・終了。開放指示を受理しない。 |
| `switch/auth_monitor.c` | `auth_on_event(AuthMonitor *m, const Event *e, MonoMs now) → Rc`、`auth_request_sta(AuthMonitor *m, const PortBinding *p, const uint8_t mac[6], RequestId id, MonoMs deadline) → Rc`、`auth_snapshot(const AuthMonitor *m, uint8_t port, Session *out) → Rc` | ctrl_ifaceのイベントとSTA照会、ポート状態を照合し、current世代を生成。期限不明・MAC競合はUNKNOWN。同一ポートの複数STAを扱わない初期案で、その場合は全閉鎖。 |
| `switch/policy.c` | `policy_plan(const Session sessions[2], const DatapathView *seen, MonoMs now, PolicyPlan *out) → Rc`、`policy_invalidate(SwitchCtx *s, uint8_t port, Reason reason, MonoMs now) → Rc`、`policy_on_result(SwitchCtx *s, const Event *e, MonoMs now) → Rc` | 先に失効・断・不明を評価。両セッションが現行・有効でfreshなら方向別に同じ最小期限を設定。応答は現在の世代・要求IDと読戻しが合致したときだけ反映。異常は許可を停止し撤回・再同期。 |
| `switch/datapath.h` | `open(const DpConfig *cfg, Dp **out) → Rc`、`resolve_ports(Dp *d, PortBinding out[2]) → Rc`、`apply_policy(Dp *d, const PolicyPlan *p, MonoMs deadline) → Rc`、`invalidate(Dp *d, const Generation *g, RequestId id, MonoMs deadline) → Rc`、`read_policy(Dp *d, RequestId id, MonoMs deadline) → Rc`、`read_counters(Dp *d, RequestId id, MonoMs deadline) → Rc`、`dispatch(Dp *d, int fd, uint32_t mask, Event *out) → Rc`、`close(Dp *d) → void` | `DpOps` の関数ポインタ契約。送信完了、エラー、読戻し完了をイベント化。ループが唯一の所有者。非同期入力をコピー。外部プロセスの共有構成を削除しない。 |
| `switch/datapath_nft.c` | `dp_nft_open(const DpConfig *cfg, Dp **out) → Rc`、`nft_submit(Dp *d, const PolicyPlan *p, MonoMs deadline) → Rc`、`nft_on_readable(Dp *d, int fd, Event *out) → Rc` | rtnetlinkとlibmnl `mnl_socket_open/sendto/recvfrom`・`mnl_cb_run`。専用テーブル・両方向ガード、期限付き許可をバッチ。seq/portidと全ACKまたはエラーを検査し、実ルールと集合を読戻す。ENOBUFS・切詰め・状態不一致は全閉鎖へ。専用fdを所有。 |
| `switch/datapath_ovs.c` | `dp_ovs_open(const DpConfig *cfg, Dp **out) → Rc`、`ovs_submit(Dp *d, const PolicyPlan *p, MonoMs deadline) → Rc`、`ovs_on_readable(Dp *d, int fd, Event *out) → Rc` | OVSDB `monitor/transact` とOpenFlow Hello/Features、FlowMod/Error/Barrier/Multipart Stats。ofport、接続世代、cookie、XIDを照合。単一writer、既定drop、明示出力。方向の部分適用を観測したら閉鎖・読戻し。必要に応じ、承認されたbundle方式を比較。 |

### フェンス、遅着、閉鎖期限

1. 認証世代を作るときに、閉鎖を確認した後で試行開始の単調時刻を記録してから認証交換を許す。許可期限は信頼できるNAS観測の上限（Session-Timeoutと起点）を優先する。公開IPCで両方を取れない場合は、開始時刻が認証より前であることを立証でき、サーバーが固定300 sを返すと確認できる試行に限り、開始から300 sを保守的な上限とする候補。立証不能なら閉鎖。再開・リセット時に以前の世代を流用しない。
2. 両方式とも許可操作は一つの書込み系列で直列化する。失効時は先に世代を更新し、未送信の許可を破棄する。送信済み操作の遅着はローカル結果を無視するだけでは防げない。書込み順が保証される経路で閉鎖を適用後に読戻し、応答が不明な場合はアクセス経路の独立閉鎖を求める。再接続では旧制御接続を終え、管理対象ルールを削除して既定拒否を確認してから新規認証を受ける。
3. 通常閉鎖の候補は検出後1 s以内、監視周期250 ms、状態の鮮度500 ms、データパス許可の上限3 s、残り1.5 s以下で更新検討。期限はA・Bの短い方と3 sの最小値から適用遅延の余裕を引く。相対タイムアウトを過大に指定しない。OVSは秒単位で切り下げ、0を永久許可として送信しない。候補値はレビューと実測で確定。
4. Controller停止時とovs-vswitchd停止時は別に測定する。Aのカーネル期限とBのOpenFlow期限＋secureについて、実際に閉鎖するまでの連続トラフィックを比較。Bのカーネルフローが残る場合や接続断時に旧操作を順序づけられない場合は、独立したホスト側QMPゲートまたはゲスト内の独立監視で両アクセスを物理的に閉じる案を評価する。常駐監視を導入する場合の権限・端点・ポート実状態確認は未承認。猶予超過時は隔離・不合格とし、制御面のACKだけで遮断済みにはしない。

[Linux nf_tables UAPI](https://docs.kernel.org/netlink/specs/nftables.html) · [OVSDB RFC 7047](https://www.rfc-editor.org/rfc/rfc7047.html) · [OpenFlow 1.3.5](https://opennetworking.org/wp-content/uploads/2014/10/openflow-switch-v1.3.5.pdf) · [OVSカーネルデータパス](https://docs.kernel.org/networking/openvswitch.html) · [RFC 3580](https://www.rfc-editor.org/rfc/rfc3580.html)

## 5. RADIUS監視

`RadiusCtx` は `Loop, Child, ServerState, LogCursor, Log, AppConfig` を所有。 `ServerState` はOFFLINE、STARTING、RUNNING_UNVERIFIED、READY_OBSERVED、STOPPING、FAILED。 `LogCursor` はdev/inode、読取り位置、部分行、回収済み境界と欠測数。

| ファイル | 関数・引数・戻り値 | 呼出と処理・異常 |
|---|---|---|
| `radius/main.c` | `main(int argc, char **argv) → int`、`rad_init(RadiusCtx *r, const AppConfig *cfg) → Rc`、`rad_dispatch(RadiusCtx *r, const Event *e, MonoMs now) → Rc`、`rad_shutdown(RadiusCtx *r, MonoMs deadline) → Rc` | 設定、ログ読取り、前景子の起動を順に調整。プロセス起動と認証成立は別状態。停止時は子回収、残ログ読取り、fd解放。 |
| `radius/menu.c` | `rad_menu_parse(const char *line, size_t len, MenuInput *out) → Rc`、`rad_menu_render(const RadiusCtx *r, int out_fd) → Rc` | 開始・停止・状態・結果・終了。監視アプリの停止は認可判断を送らない。 |
| `radius/server.c` | `rad_server_start(RadiusCtx *r, MonoMs deadline) → Rc`、`rad_server_poll(RadiusCtx *r, MonoMs now, Event *out) → Rc`、`rad_server_stop(RadiusCtx *r, MonoMs deadline) → Rc` | `child.c` 経由で絶対パス、`-f -d <raddb>`。起動ログ＋専用リスナーで準備状態を観測し、候補10 sでTIMEOUT。再起動は明示。停止猶予5 s候補。 |
| `radius/result_reader.c` | `result_open(LogCursor *c, const char *path) → Rc`、`result_next(LogCursor *c, RadiusResult *out) → Rc`、`result_close(LogCursor *c) → void` | 所有する読み取りfdを監視。候補250 msごとに最大32行、1行2048 B。部分行は保持、異常長や欠測は報告。旧inodeを読切り新inodeを別ストリーム化。NAS相関不能を拒否と混同しない。読取りが停滞する保存先は実行前に除外またはワーカーで切離す。 |

[FreeRADIUS 3.2.11 radiusd](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/src/main/radiusd.c) · [linelog](https://github.com/FreeRADIUS/freeradius-server/blob/release_3_2_11/raddb/mods-available/linelog)

## 6. 未決事項・レビュー

RFC 9190のstaplingを満たすRADIUS実装、採用版と署名・ハッシュ、公開IPCでのNAS期限取得、独立閉鎖の必要条件、運用上の数値は本書で最終承認しない。対応候補と判定はビルド・試験仕様に明示する。Level 3確認案は「遅着した許可の結果を無視するだけでは何が防げないか」「RADIUS停止とController停止でなぜ許可期限の根拠が違うか」。回答・評価・補足はレビュー後に記録する。 [ビルド仕様](level0_build_specification.md) · [試験仕様](level0_step06_test_specification.md)
