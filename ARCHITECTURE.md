# NOVA 架构评估与渐进迁移方案

本方案依据当前代码及 Microsoft Win32 官方文档。日期：2026-09-07。

## 结论

采用**静态链接的模块化 C 单进程**：一个 UI 线程拥有所有窗口和可变业务状态；按需启动一个后台工作线程处理图标、文件与 Shell 服务。优先划清依赖、生命周期和资源上限，而不是引入框架、数据库、常驻服务或通用插件系统。

分成多个 `.c` 文件本身不会降低内存，也没有必然的运行时开销。实质收益来自减少重复 Shell 调用、限制缓存和队列、避免消息线程阻塞，以及可独立测试的状态转换。

## 当前问题（代码证据）

| 位置 | 问题 | 影响 / 优先级 |
|---|---|---|
| `main.c / refresh_apps` | 搜索每次 EN_CHANGE 都重建图像列表，再读所有匹配文件的图标 | 重复 I/O、Shell 扩展阻塞、GDI 对象分配；P1 |
| `main.c / dispatch_launch` | ShellExecuteW 仍同步运行在 UI 线程 | 慢关联程序可短暂卡住 UI；计时器只分散发起时间，不等于后台执行；P1 |
| `main.c / save_config` | 用户操作在 UI 线程同步提交完整 JSON 快照 | 有界数据下保持事务与原子替换；后续可测量并合并高频配置写入；P2 |
| `main.c` | 数据、绘制、输入、注册表、持久化等共享静态全局状态 | 生命周期隐含，改一处难评估其他影响；P1 |
| `main.c / insert_path` | 固定 MAX_PATH，路径比较策略分散，默认项目依赖 PATH / 当前目录 | 长路径受限，启动目标易受环境影响；P1 |
| `tests/core.c` | 为访问静态函数直接包含 main.c | 测试与窗口实现紧耦合；迁移后逐步移除；P2 |
| 自绘标题栏、ListView | 手工命中测试 / DPI 与系统控件混合 | 需回归键盘、最大化、缩放、多显示器与辅助功能；P2 |

性能事实：以前的 1.45 MB 是主动清空工作集后的瞬时结果，不能当作真实内存需求；句柄总数稳定也不能证明 GDI 无泄漏。需同时测私有提交、工作集、GDI/USER 对象和交互延迟。

## 目标依赖与职责

```text
src/
  main.c                    初始化、组装、消息循环、退出（目标 <150 行）
  core/
    batch_task.[ch]         批量任务目录、独立子任务命令的校验、容量、去重与快照规则
    file_command.[ch]       文件窗格命令预设、默认项与有界集合规则
    workspace.[ch]          工作区数据规则；无 HWND、文件 I/O、线程
    launch_queue.[ch]       有界队列、快照、取消、结果；通过回调派发
    model.[ch]              AppState、稳定 ID、校验、版本迁移（后续）
  app/
    controller.[ch]         命令编排：操作 model -> 保存 -> 通知 UI（后续）
    jobs.[ch]               有界任务、代次、结果回收（后续）
  platform/
    batch_runner.[ch]       以系统 cmd.exe 和独立工作目录执行自定义命令
    storage.[ch]            UI 线程内存事务、配置数据校验与稳定 ID
    config_json.[ch]        JSON 读取、原子保存、备份、只读 SQLite 迁移
    shell_icons.[ch]        图标提取与所有权；不修改系统图像列表
    launcher_win32.[ch]     ShellExecuteExW、错误码、工作目录（后续）
    config_win32.[ch]       读取、校验、原子替换、备份（后续）
    startup_win32.[ch]      当前用户登录启动项（后续）
  ui/
    batch_tasks.[ch]        设置入口、目录管理、逐项状态、失败详情与任务取消
    hold_drag.[ch]          长按、捕获、取消、目标命中；回调业务层
    window.[ch]             窗口过程与控件生命周期（后续）
    caption.[ch]            标题栏、命中、置顶（后续）
    workspace_view.[ch]     图标、筛选、选择、滚动（后续）
    theme.[ch]              字体、尺寸、颜色、DPI（后续）
```

UI 依赖 controller 与 core 的只读视图；controller 依赖 core 和平台接口；core 不反向引用 UI。平台函数返回结果结构，禁止内部 MessageBox 或修改工作区。仅 UI 层决定提示文案与刷新范围。新增 Windows 集成功能优先扩展平台接口；不用“所有模块共用的全局变量头文件”替代设计。

## 状态与资源所有权

- 日常业务数据与 Git 快照分离：任务/子任务、工作区/启动项、命令预设、标签、收藏和语言写入被忽略的 `runtime.json`；窗口/选择/布局及 sync 身份写入 `local.json`。`nova.json` 只作为显式交换的共享快照，运行期间不写它。版本均为 1，SQLite 继续作为主 UI 线程的内存事务引擎。
- 首次打开无 runtime 时校验共享快照及本机文件，再只读迁移旧 SQLite/INI，完整验证任务、命令、工作区及外键后发布 runtime/local/base/seed；保留旧 nova 原始字节到 `nova.migration.json`。存在 runtime 后不再读取共享快照；runtime 损坏、新版本或基线存在但 runtime 丢失时拒绝打开，不用旧快照覆盖。本机字段覆盖旧共享临时字段，失效的选中标签归零，非法值拒绝。
- 配置事务同目录准备并 flush 临时文件，使用 ReplaceFileW 和回滚副本发布，内存提交失败恢复磁盘及内存。相同字节不替换，startup 分别更新 runtime/local 的 backup。首次发布附带 `runtime.base.json` 合并基线及不可变 `runtime.seed.json` 首次规范化结果，旧 JSON/SQLite/INI 与旧备份均保留。完整关系表保存未装载项，容量/UTF-8/重复键/外键及各业务版本校验保持不变。
- `config_snapshot.bat -Action Migrate` 在旧版关闭后完成本机迁移，备份并确认共享文件仍为迁移来源，验证 Git HEAD 快照后仅清理旧的未提交 nova，并以 HEAD 为基线保留本机新增。已暂存、有冲突或迁移后修改的共享文件拒绝清理，不 commit/push。`--migrate-data` 仅迁移和备份，不清理 Git、不打开 UI、不执行任务。
- 显式 Import/Export 使用既有稳定 ID 语义三方合并：基线、本机 runtime、共享 nova；独立新增保留，同实体编辑/删改、排序或容量冲突拒绝。脚本持有同名单实例 mutex 的句柄阻止应用写入，并重新核对输入字节；原生 `--check-data <isolated-directory>` 无界面校验原始输入和合并结果，不读取用户 AppData。原始文件与预览在被忽略的 `.snapshot-*` 中保留，全部临时文件 flush 后才发布，失败按相反顺序恢复。Import 只更新 runtime 和远端基线；Export 同时更新 runtime、nova 和合并后基线，均不修改 local、凭据或同步缓存。seed 解决首次旧任务迁移分配 ID 后原始快照未变的识别。
- 仓库内程序向上查找 `.git` 与 `config/nova.json`，独立程序使用 exe 旁 config。Git 和包中仅保留共享快照；构建/部署不自动导出本机数据，计数/哈希只描述共享快照。旧 sync_config/resolve_config 继续合并 Git 快照，不操作 runtime。

- 一个 AppState 在主线程持有。工作线程只接收不可变任务快照，结果带稳定 item_id 与 generation；搜索/切换后丢弃过期结果。
- 导入、排序、跨区移动都经过命令；先验证容量、索引、重复路径，再提交。失败不半删半加。
- HICON 明确 owned / borrowed；本轮 shell_icons 返回 owned HICON，调用者必须 DestroyIcon。系统 HIMAGELIST 只借用，绝不修改或销毁。
- 字体、画刷按主题/DPI 创建一次，销毁窗口时统一释放。图标缓存先按需创建，设数量和字节上限。
- 定时器只在有工作时存在。关闭时取消待启动项；拖动在 Esc、失焦、丢失捕获时停止。禁止 TerminateThread。

## 并发、缓存与性能预算（目标，尚未达标声明）

1. UI 只做内存筛选、布局与局部绘制。100 ms 搜索去抖；不要每次按键重新提取图标。
2. 一个惰性后台线程，COM 初始化/卸载在同一线程完成。队列最多 64 项，启动快照最多 20 项；启动请求优先于装饰性图标查询。空闲用事件阻塞等待，不轮询。
3. 图标缓存 key 包含规范路径、尺寸、DPI、文件更新时间；建议最多 128 项且约 2 MB 像素预算，LRU 淘汰。搜索复用缓存。只有 DPI 或图标版本改变才重建图像。
4. UI 收到完成消息时校验 generation，仅更新相应图标。PostMessage 失败必须回收结果；窗口销毁后不再投递。线程任务不能持有已销毁控件。
5. Shell 扩展是进程内第三方代码：后台线程改善响应，不提供安全隔离，也无法保证取消正在进行的 Shell 调用。若支持不可信网络目录或插件，可选按需 helper 进程隔离；不要默认付出多进程常驻成本。
6. 配置写入可去抖 300–500 ms，显式退出做最后一次提交。使用同目录唯一临时文件、完整写入检查、FlushFileBuffers、替换/备份；读取限制大小与条目数，损坏时回退备份而非静默覆盖。
7. 不使用 EmptyWorkingSet / 强制缩减工作集作为优化指标。建议本地空闲 CPU <0.1%（说明总核/单核口径）、常用操作 P95 <50 ms，实际内存预算通过无自动化注入的 Release 基准确定。

## 安全设计

- 普通用户运行，保持 asInvoker；开机启动仅改自己的 HKCU Run 值，禁用只移除此值。
- 导入与执行分离。拖入只记录路径；双击工作区才触发批量执行，脚本也会执行，因此界面明确说明。批量过程禁止重复入队，Esc 只取消尚未发出的项目，不杀死已启动应用。
- 使用 Shell API 的目标/参数字段，不把用户路径拼进 cmd / powershell 命令字符串；不使用 runas 自动提权。未来参数功能需分字段持久化。
- 默认内置程序使用已解析绝对路径，配置中的相对路径要按明确基目录解析；不能把当前目录当作可信程序搜索源。
- 批量任务最多 16 条，每条保存名称、命令（2047 字符）、目录（24 个）与顺序/并行模式。UI 线程拥有集合与窗口，同一时刻执行一条任务。协调线程持有不可变快照；顺序模式逐目录等待，并行模式最多创建 24 个目录工作线程，各自启动一个受 Job Object 管理的系统 `cmd.exe`，目录单独传入。子进程标准输入连接到 `NUL`，标准输出和错误由专用读取线程持续排空，只保留有界的末尾内容供失败诊断。进度回调只投递消息，所有窗口状态更新仍在 UI 线程。取消会触发每个活动 Job Object 终止完整进程树并跳过未开始项；协调线程在所有目录线程结束后汇总结果并释放句柄。
- 集合保存在 JSON settings 的 `batch_tasks` scope，Version=3，带 Count 和逐任务字段及稳定 64 位 ID；保存整组配置使用一个事务。首次加载将旧 `batch_git_pull_main` 配置迁移成第一条，保留旧 scope。缺失字段、无效模式、重复目录、超长字符串、超容量与更新版本数据会拒绝加载，避免覆盖。空集合有明确版本标记，不会重新迁移旧任务。Version=1 的已有集合在一个事务中分配稳定 ID 并升级；Version=2/3 会拒绝缺失、重复、溢出的 ID。Version=1/2 在验证整组数据后事务升级至 Version=3，每个目录新增必填 StepCommand 字段；空值明确表示继承原任务命令。独立命令随目录删除一同移动，编辑目录时仍拒绝重复路径。工作线程从不可变快照按目录索引选择独立命令或默认命令，不改动工作目录与命令分开传递的约定。
- 工作区批量任务入口沿用 items.target，使用内部 `nova-batch:<id>` 引用，不创建磁盘 .lnk 文件。main.c 在任何 Shell 调用及测试替身之前识别此类型，解析失败或任务已删除时拒绝启动。UI 以任务当前名称呈现，并通过主窗口消息添加到用户选择的普通工作区。
- 多个任务快捷入口通过 core 有界 FIFO 队列提交不可变快照，最多 16 条（包含当前任务），按 ID 对运行中/待执行请求去重。UI 仍只调度一条活动任务；协调线程结束后在 UI 线程启动下一条。取消/退出会清空待执行任务；目录并发仍由各任务自己的模式决定。任务配置与启动项保存不执行任何命令。
- 单独执行选中子任务时，UI 保存有效编辑，再提交仅含该目录与有效命令的快照。UI 线程维护最多 24 个活动槽，每槽独立拥有工作线程、取消事件与源行索引；工作线程仅保存槽编号，进度和完成事件在 UI 线程映射回当前源行。单行请求立即独立启动，不受整组顺序/并行模式影响，同一活动行拒绝重复提交、编辑与删除；其他空闲行可以执行、编辑、删除，也可以新增行。删除空闲行时同步调整活动槽索引，避免结果错位。任务名称、默认命令、模式及任务切换保持锁定；整组执行仍独占调度并锁定编辑。所有单行槽共享活动任务 ID，最后一个槽完成后才启动排队的下一条整组任务。“取消选中项”只触发对应单行槽的取消事件，在 UI 线程标记取消中，不影响其他槽及整组任务队列；完成后允许该行编辑与重启。“取消全部”与退出触发所有活动取消事件并清空队列；每槽完成独立释放句柄，退出时等待工作线程返回后释放句柄及待处理事件。未运行且配置未变的行保留原结果，异步完成不会覆盖下方未保存的编辑。
- 自身 DLL 加载使用可信搜索路径与绝对路径；对任意扩展 DLL 不作进程内自动加载。导入文件中的文字不能成为应用控制指令。
- 配置使用 schema_version、文件长度与字符串边界校验；保存错误应保留内存状态并提示，不声称成功。同步或共享目录等更强攻击场景需要另行设计 ACL / 重解析点策略。
- 文件窗格命令预设最多 16 条，名称和命令非空且名称不重复；默认索引必须有效。整个集合在 JSON settings 的独立 `file_commands` scope 中事务替换，未知版本或损坏数据会拒绝加载且不会被默认值覆盖。工具栏只把已保存命令传给既有 `cmd.exe` 执行入口，当前窗格目录仍通过独立的 `lpDirectory` 字段传递。

## 本轮已实施与后续顺序

### 已实施：原生 SSH/SFTP

- `core/server_profile.[ch]` 是不依赖 Win32 的连接、稳定 ID、远程地址和路径规则。
  `ssh_servers` scope Version=1 通过 JSON 事务整体保存最多 16 条配置；启动时拒绝
  缺失/超限字段、未知版本、重复名称/ID、无效端口。标签保存 `nova-ssh:<id>:/path`，
  远程路径区分大小写，恢复时保持断开。
- `platform/ssh_client.[ch]` 封装 libssh2/OpenSSL、Winsock、SFTP 与 exec。
  libssh2 1.11.1 保持 upstream 原样，OpenSSL 静态开发库来自构建工具链，许可证随包发布。
  协商排除旧 RSA-SHA1、弱 KEX 和 SHA1 MAC。RSA-SHA1 解析代码仍编译，因为 upstream
  1.11.1 需要它解析 RSA 公钥 blob；不代表允许协商旧签名。
- `ui/ssh_view.[ch]` 拥有连接对话框、远程文件列表和独立的交互终端视图。file_manager
  本地 Tab 继续持有 IExplorerBrowser，远程 Tab 持有独立原生子窗口，共用导航与保存。
  远程命令绝不回退到本机执行。本地 Shell 操作不变。
  每个 Pane 独立持有 ServerMode，只决定新标签的选择流程，不改变已有 Tab 的类型和
  命令目标。服务器模式由原生菜单选择稳定服务器 ID，再认证并创建标签；取消或满容量
  不创建视图/连接。本地模式从此窗格已有的本地目录创建标签，没有时使用用户目录。
  `files/PaneN/ServerMode` 作为 0/1 本机偏好写入 local.json，并纳入加载边界校验，
  不改变共享目录数据；旧配置缺省为本地模式，恢复模式不会发起连接。
- 每个使用网络的远程标签按需拥有一个工作线程，整个文件管理器最多 4 个，且每标签
  同时仅一个请求。这是明确的 SSH 并发子系统；UI 所有权仍在主线程。UI 提交不可变
  请求，线程独占 socket/session/SFTP，完成消息交回有界结果，节流消息报告传输进度。
  关闭时取消、唤醒并 join 线程，再释放结果、事件、窗口及运行库引用，无 TerminateThread。
  同步 DNS 解析的取消延迟仍受 Windows 影响。
- `platform/ssh_credentials.[ch]` 通过 Windows Credential Manager 的 generic credential
  保存私钥路径及密码/口令，使用当前用户、当前机器的持久性，不复制私钥文件。
  记录按稳定服务器 ID 寻址，Version=1 有界 blob 同时验证主机、端口及区分大小写的
  用户名，拒绝损坏/更新版本；修改连接目标会清空回填字段。改名或初始目录变化保留凭据。
  UI 保存/连接时先保存凭据，再事务保存共享服务器配置；JSON 提交失败时恢复凭据快照，
  恢复失败另行明确报错。清除登录信息或移除服务器会删除对应登录记录，主机 pin 独立保留。
  测试注入内存凭据后端，不读写真实登录凭据；覆盖字段回填、目标隔离和双存储失败回滚。
  凭据的内存副本和快照使用后清除，认证完成或取消后清除工作请求中的口令；私钥经有界
  Unicode Win32 API 读取后调用 from-memory 认证。指纹由用户核验后按主机/端口存入 Windows 凭据管理器，
  变化时拒绝连接。共享 JSON 不含密码、口令、私钥路径或信任记录。测试不写真实凭据库。
  连接错误带明确阶段和原始 Windows/SSH/SFTP 错误码；终端视图保留完整可复制详情，
  连接失败弹出提示。私钥载入区分公钥、PPK、UTF-16 与支持的私钥，不修改用户密钥。
- platform 层保留非交互 exec 接口用于协议回归，UI 命令统一进入 PTY。
  exec request 为固定 POSIX bootstrap；目录以单独的八进制 stdin 行传输，随后是用户
  明确输入的脚本。路径不拼入 Shell 字符串，哨兵保留末尾换行。无 PTY，发送脚本后 EOF；
  持续排空 stdout/stderr，保留最多末尾 64 KiB，显示截断与退出码。取消、超时、断线
  不承诺杀死远端进程，也不自动重试写操作或命令。
- 文件操作使用 SFTP，不解析 `ls`、不拼接 `rm`/`cp` 命令。永久删除需确认，递归不跟随
  符号链接。传输只创建不存在的目标，失败仅清理本次新建单文件，目录可能部分完成并报错。
  列表上限 10000，递归 32 层/10000 项；拒绝截断、非法 UTF-8、不安全的 Windows 名称、
  symlink/reparse 递归。首版单项选择，远程目录移动使用 rename，远程复制限普通文件。
  跨服务器复制留待后续。
- 远程 Tab 增加文件夹/终端双视图。`ui/terminal_view.[ch]` 在 UI 线程持有
  libvterm 0.3.3 的屏幕、Win32 字体、光标及最多 1000 行滚动历史（每行最多 500 列）；
  upstream 源码保持原样并静态链接，不启动本地终端或 helper。服务器输出不能设置
  Windows 标题或读写剪贴板，剪贴板仅由用户的复制/粘贴动作访问。
  原有每 Tab 工作线程仍独占 SSH/SFTP/PTY，终端使用独立 channel，不增加线程。
  网络事件、输入事件、任务事件及取消事件唤醒工作线程，空闲不轮询。
  输入和输出分别使用临界区保护的 64 KiB 有界缓冲；输入满时整次拒绝，输出满时
  停止读取并施加背压，避免截断 UTF-8 或终端控制序列。UI 合并消息后排空输出，
  所有 libvterm 处理、绘制与窗口操作都保持在 UI 线程。
  PTY 启动使用固定 POSIX bootstrap，目录通过八进制 stdin 数据帧单独传递；
  bootstrap 读取时关闭回显及规范行缓冲，随后 `stty sane` 并启动用户的交互 Shell。
  支持 ANSI、UTF-8、备用屏幕、终端键盘输入和窗口尺寸通知。切换视图保留 Shell；
  文件目录与 Shell 目录在启动后独立。断开/关闭会取消并 join 同一个工作线程，
  EOF 或终端错误关闭连接且不自动重试。地址栏命令会切换到终端；PTY 启动期间仅暂存
  一条明确提交的命令，启动成功后发送一次，失败、取消或断开时清除，重连不重放。
  文件夹模式只保留文件列表及文件操作控件。会话、屏幕和模式只在内存中保留。

`test-ssh.bat` 验证规则和事务；`tests/ssh_fixture.py` 以临时目录/密钥、仅监听
127.0.0.1 的 Paramiko 服务器验证实际协议及命令 stdin 帧，不连接用户服务器。
`test-files.bat` 验证远程视图隔离和禁止本地命令回退。

已实施：workspace 数据结构与移动规则、launch_queue 队列快照、batch_task 有界目录规则、batch_runner 通用命令与顺序/并行调度、无快捷方式叠加的图标读取、hold_drag 长按交互，均独立编译；新增模块测试不启动真实应用。UI 仍由 main.c 编排，旧持久化/注册表代码尚未迁走。

下一步按风险顺序：

1. 抽出 config/startup/launcher 接口，先补兼容旧配置的回归；引入 AppState 与稳定 ID。
2. 抽出窗口/标题栏/主题，把 main.c 缩为组装入口；迁移现有窗口测试，移除 include main.c。
3. 引入后台 jobs 和有界图标缓存，测搜索/网络路径响应与内存后再考虑额外线程。
4. 补 Unicode 长路径、多屏 DPI、配置损坏恢复；有明确插件需求再引入隔离 helper。

## 验证矩阵

- 单元：前后排序、尾部放置、跨区移动、满容量与重复失败不改变数据、批量快照、失败计数、取消和重复点击。
- Win32 集成：长按阈值、点击/双击不误拖、捕获丢失、Esc、过滤态禁止排序、鼠标释放在窗外、快捷方式图标与启动路径保留。
- 启动测试使用 fake callback，不在自动测试中运行用户工作区的脚本或应用。
- 性能：Release / 无调试器和 UI 自动化，记录硬件、系统/DPI；采样空闲 60 秒、100 次切换/搜索、20 项批量发起。跟踪 Private Bytes、Working Set、CPU、GDI/USER 对象、任务与缓存峰值；另列外部应用资源，不能归入 NOVA 内存指标。

## 官方依据

- [SHGetFileInfoW](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shgetfileinfow)：系统图像列表只读、图标所有权、COM 初始化，以及建议后台调用以免 UI 阻塞。
- [ShellExecuteExW](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shellexecuteexw)：Shell 启动及 COM/Shell 扩展相关约束。
- [SetCapture](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setcapture)：鼠标捕获与释放约束。
- [DLL Security](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-security)：可信 DLL 搜索路径、防止不安全目录参与加载。

## 已实施：原生设备与同步

- `core/sync_model.[ch]` 保存最多 16 台设备、16 个目录绑定的有界规则及 Gear 切块边界，保持无 Win32/IO/UI 依赖。`platform/sync_settings.[ch]` 将版本化的 `sync` scope 整体事务保存到 local.json，不进入共享 JSON；导入旧身份与配对时全部暂停。
- `ui/sync_manager.[ch]` 拥有原生注册、发布/订阅、批量检查、版本选择、进度及最多 24 条会话记录。所有 HWND、主配置、COM 与控件均属于主 UI 线程；语言切换即时更新，用户名称保持原文。新配对先在草稿中编辑，保存前不产生持久绑定。
- 目录状态由 core 的 `SyncFolderFacts → SyncFolderState` 派生：服务器已确认的接入关系、自动调度偏好、比较快照及操作错误保持独立；UI 不用一个状态字符串兼任这些事实。服务器状态未加载时关系为待确认，缺少本机绑定时为待接入；接入失败保留本机配置并允许重试。文件比较在操作开始、成功刷新和服务器切换时失效，成功传输/解决冲突在同一客户端连接内重新检查后返回；UI 工作线程不再另建连接覆盖结果。检查失败不更改自动偏好，传输失败暂停该目录的自动调度。
- 服务端 `binding_status` 为每个绑定聚合未接收版本和缺块等待数，普通 status 与管理状态共用实现；无需 schema 迁移。它按版本回执/接收端库存判断，不代表远端目录的实时内容或在线状态。旧服务端缺少计数时 UI 明示未知；数据有界且整份校验后替换。目录详情分别呈现文件版本和设备绑定，勾选只决定批量范围，当前选择不随后台任务改变。
- 同步只有一条工作线程，每次拥有不可变请求快照、独立 SSH socket/session/exec channel、取消事件和磁盘 SQLite 连接。它不访问 UI 配置连接。进度通过临界区最新值与合并消息交回 UI；接收删除通过消息在 UI 线程调用 IFileOperation，保留确认/回收站语义。关闭管理窗口只隐藏；退出取消并 join，等待期间处理删除请求以免死锁，之后才释放资源。
- `platform/sync_client.c` 管理扫描、不可变 outbox、接收 journal、确认和目录绑定；`sync_files.c` 管理 hash、原子缓存及磁盘索引；`sync_wire.c` 在现有 libssh2 上实现有界帧与静态 zlib 压缩；`sync_json.c` 管理有界 UTF-8 JSON。原生客户端不启动本机 Python、浏览器、监听端口、服务或额外进程。远端固定命令从 stdin 接收编码路径，路径不插入 shell 语法。
- `platform/app_log.[ch]` 为主线程和既有 worker 提供本地 UTF-8 诊断日志，随原生聚合对象构建。主入口在配置目录确定后初始化、worker 结束后关闭；SRWLOCK 串行 append/轮转，无常驻文件句柄或新线程。`config/logs/` 的当前/备份文件各限 2 MiB，写入失败不改变业务结果与 GetLastError。同步事件以进程/任务关联，文件判定有界采样并使用路径哈希，不写凭据、文件内容或完整工作路径；包与 Git 排除日志。
- 通用 `NovaLogSpan` 使用原子分配的进程内 op 与 parent，随 UI 请求、worker 完成事件及活动槽传递；UI 记录接受、取消、投递、消费/丢弃，后台平台记录阶段、原始错误码及耗时。配置事务将 op 显式传给 JSON 发布层以关联各文档的原子替换、内存提交及逆序恢复，集合保存与迁移保留父操作。批量任务按 UI 请求→任务→目录→命令关联；SSH 按 connection→操作关联，同步额外关联 UI parent/run/connection。终端数据、原始命令/输出、配置值及连接端点不进入日志，绘制/鼠标/轮询/逐包事件不记录；Shell 派发接受不能当作文件操作完成。`src/core` 不调用日志或引入 Win32 依赖。
- 发布版本按内容哈希判定，等长文件即使时间未变也校验；仅时间变化只更新本机观察字段，不创建新清单。接收端仍验证版本父链、缓存和 hash，若工作内容已一致则持久确认而不重建文件。保存绑定保留索引和远端回执；检查仍会遍历哈希所有符合过滤规则的文件，进度明确标记无内容传输。
- `config/sync/client/` 保存兼容旧协议的 files/outbox/inbox SQLite 表、SHA-256 块与下载断点；flush 内容并持久记录 APPLIED 后才确认。云端用接收端库存免传已有块，确认后回收无引用块。此缓存不可随意清理，目前没有自动历史 GC。同步工作目录保持普通目录，临时重建文件通过校验后原子替换；冲突、重解析点和容量失败停下任务。
- `sync/server/` 是同项目维护的 stdlib Python SSH broker，部署升级保留队列；bind/unbind 仅改元数据。云端上限与服务器磁盘保留量控制未交接数据，不要求容纳全部工作目录。协议、限制与恢复见 `sync/README.md` 和 `sync/PROTOCOL.md`。自动模式只有用户启用的目录才传输，失败暂停；默认迁移不启动实际传输。

### 已实施：内置部署与服务器迁移

- `platform/sync_server.c` 使用既有工作线程、独立 libssh2 通道与有界协议。`nova.rc` 将六个服务端源文件嵌入 EXE，固定引导命令只从 stdin 接收可信引导代码，目录与参数仍以 JSON 数据传递；不启动本机 Python、PowerShell、ssh.exe 或服务。UI 候选服务器独立于当前连接，只有验证实例/迁移祖先链及节点身份、成功保存本机配置后才切换。探测其他候选不会替换活动目录组。
- 远端 `chunksync/control.py` 同时作为独立引导与 broker 门禁模块。部署校验文件哈希/语法，将不可变版本写入 releases，验证兼容队列后原子发布版本指针。已有配额和数据保留，未知非空目录与目标队列拒绝覆盖。首次从旧版升级拒绝仍在运行的旧协议进程；受管理版本通过逐请求共享锁与管理操作独占锁协调。
- 管理门禁锁位于可替换队列目录之外，正常 broker 请求持有共享锁并检查 ACTIVE 状态。EXPORTING 冻结源端后才备份 SQLite；目标 IMPORTING 接收有界包与校验文件，PREPARED 验证数据库及完整清单，源端 REDIRECT 持久提交后目标才 ACTIVE。进程/网络中断通过私有 server-migration.json 与远端 token/偏移继续；根目录交换中断可从 PREPARED 快照恢复。保留旧端；恢复只允许在 REDIRECT 提交之前。
- 迁移保留全部 devices/datasets/bindings/jobs/heads/objects/job_chunks/needs/inventory/receipts，以及完整块、上传分片与队列配额。每连接最多缓存两份清单并按名称索引，逐包不反复解析整份列表；清单最多 50,000 条、16 MiB，迁移祖先链最多 64 个实例。客户端只中转包，不缓存整份迁移内容。
- 服务器实例与迁移祖先链独立于设备节点身份。`sync/Manager/Instance` 作为 Version=1 的可选本机字段兼容旧配置。旧端返回结构化 moved/frozen 状态；跟随目标只保存有界 SSH 连接元数据，凭据仍由本机凭据管理器与既有首用指纹核验管理，节点和本机缓存不重建。两端 SSH 登录信息在工作线程认证后及任务销毁时清零。

### 已实施：发布订阅、批量检查与版本选择

- 设备身份仍存私有 local.json；服务器按 node_id 自动分配 A–P 内部标识，界面不暴露设备位。服务器 publishers/recipients 为追加表，在 ACTIVE 门禁内事务升级；旧设备、清单、接收记录保留。GC 必须满足全部目标接收确认，且至少有一台订阅端。
- 新订阅回填历史 recipients 并重新标记待接收版本。overview 报告当前文件头及所需版本链的内容可用性；repairs/repair_prepare 从原发布设备缓存补回缺失内容，复用版本 ID，不回退文件头或创建伪版本。仍利用各接收端 inventory 免传已有块。取消订阅不清除未交接任务。
- UI 在主线程顺序调度最多 16 个目录的请求；每个 worker 独占 SSH、SQLite 和请求快照。CHECK 使用临时表比较文件哈希、基线与远端头，不上传或应用工作文件；推送与拉取分别限制方向。批量任务支持勾选，取消停止后续调度，连接/迁移错误停止整批，普通目录错误独立呈现。
- 当前文件版本的本机/服务器选择携带所检查的本机 SHA 和服务器版本。替换前复制并校验私有 recovery/<sha>/<相对路径>，保留普通文件名。接收链沿用 inbox 的 APPLIED/ack 约束；保留本机时在最新接收基线上发布新子版本。versions 附加表保存替换前清单；过期选择拒绝。界面只提供当前两端版本选择，不自动合并文本。
- 服务器配置在现有已认证 SSH 通道执行固定引导：当远端账户本身为 root 时可通过 apt-get/dnf/yum/apk 安装缺失 Python；无 sudo、提权或本机子进程。探测不会安装软件。路径、配额、迁移和过滤/删除选项收进高级设置；所有界面和错误保持中英双语。

## Sidebar monitoring and workspace display order

- The monitor configuration and sampling helpers are in `src/ui/monitor.inc`, included by the native main window; the UI thread owns the timer and bounded rendering state. Optional PDH/NVML libraries load by absolute system-directory path; unsupported counters remain unavailable and libraries are released on shutdown. The optional native sensor providers include Intel RAPL Package0 PDH power, ACPI thermal-zone PDH readings and read-only Windows Storage temperature queries on fixed volumes. CPU core temperature is never inferred from ACPI zones. Disk query rate is bounded to once per second. No new runtime, elevated process or service is installed.
- The per-hardware hover detail in `src/ui/monitor_detail.inc` is a single UI-thread-owned, non-activating Win32 popup owned by the main window. It is positioned in screen coordinates immediately above its owner, not independently topmost, so embedded ExplorerBrowser child windows cannot paint over it. It remains bounded to the main client area, reuses its HWND for sampling updates, and hides on mouse leave, drag, layout changes, main window movement or deactivation.
- The monitor settings use the existing transactional JSON store. Attribute masks, display permutation, columns and interval are bounded; a failed save restores the prior configuration. Workspace display order uses stable IDs in the app settings, separately from the underlying workspace array and fixed Files index. Row-to-workspace mapping is applied to selection and launch-item drops.

## Top-bar refactor, Dynamic Floating Dock, Clover Menu, and Design Tokens

- **Design Tokens (`src/theme.h`)**: Resolves `NovaTokens` cleanly across Classic (`Obsidian Dark`, `Kyoto Paper Light`) and optional `Apple` (`Light`, `Dark`, `Follow system`) themes, including accent preset, UI density, rounded radii, translucent glass alpha, and motion toggle. Preferences persist in `local.json`/`runtime.json` (`ThemeStyle`, `ColorMode`, `AccentPreset`, `UiDensity`, `TranslucentEffects`, `AnimationEnabled`, plus `Dock*` keys) with bounded validation in `src/platform/storage.c`.
- **Dynamic Floating App Dock (`src/ui/dock.[ch]`, `src/ui/overlay_gfx.h`)**: Dual-host Win32 UI (`NovaDockBar` child bar + `NovaDockOverlay` owned non-activating `ULW_ALPHA` layered popup rendered on 32-bit premultiplied BGRA surfaces). A single QPC-driven 16 ms timer coordinates downward overlay expansion, nonlinear quadratic edge-triggered auto-scroll, continuous Gaussian fisheye magnification, non-overlapping cumulative icon displacement, and hold/threshold drag reordering for up to `MAX_APPS = 64` items per workspace.
- **Clover Function Menu (`src/ui/clover_menu.[ch]`)**: Layered main menu + auto-flipped submenu owning deep-copied child item arrays/strings so stack-built callers in `src/main.c` cannot create dangling references. Houses workspace switching/management, add actions, `Ctrl+K` search, 12-layout switcher, file views, favorites, Servers, and Tools.
- **Title-bar Hardware Monitor (`src/ui/monitor.inc`, `src/ui/monitor_detail.inc`)**: Embedded right-aligned inline telemetry strip inside the 36 px title bar (`ID_SYSTEM_DASHBOARD`), separated from the Dock; hover renders an `ULW_ALPHA` layered card (`NovaMonitorDetail`) with CPU topology (`GetLogicalProcessorInformationEx`) and per-core PDH loads alongside disk/GPU/RAM/net sensors.
