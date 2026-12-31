# V6 唯一阶段看板

## 2026-12-31 · M2-LA-11 连续拍录与家长待整理入口

[固件构建核验](M2_LA_11_PHOTO_CONTINUE_BUILD.json) 完成，283 项主机测试通过。重拍和上传成功后的「继续拍照」复用已暂停的相机会话，闲置 90 秒释放，下一张仍需独立确认。收到 201 后推进一次档案版本，档案冲突须刷新。配套加速器 63d3754 在隔离构建中为家长「错题与打印」加入当前学生的待整理入口，合成数据入箱、确认、去重与隔离测试通过。正式部署、真机连续拍录和家长页面实际操作待验。

## 2026-12-31 · M2-LA-11 相机预览加速与稳定选帧

cd73c3f 已通过 282 项主机测试、[整包构建核验](M2_LA_11_PHOTO_BURST_BUILD.json) 和 [ota_0 写入及启动校验](M2_LA_11_PHOTO_BURST_BOOT.json)。旧应用已备份，七个保护区域摘要一致，原配对正常，学习接口返回 200。ota_1 容量不足，未写入。无 NAS 变更。

预览使用 PPA 旋转和缩放，驱动报错回退 CPU。快门比较中心区域的亮度变化和文字边缘，取得三张稳定帧或累计七帧后停止，保留一张 1080p 图，内存不足回退单帧。60 秒启动观察未采到取景事件。真机需核对 ppa_register、ppa_fallback、preview_updates、burst、stable、selected，另验重拍、返回及实拍文字清晰度。

## 2026-12-31 · M2-LA-11 纸面测光与 NAS 文档增强

[165a71e 启动记录](M2_LA_11_PHOTO_QUALITY_BOOT.json) · [图像处理与测试范围](M2_LA_11_PHOTO.md)。设备应用区已写入并校验，七区保护和学习同步正常，282 项主机回归通过。正式 NAS 已备份并上线文档增强与原图切换，旧样张灰度和原图一致性检查通过。400 秒串口观察期间无新拍照事件，真机亮度、偏色和重拍稳定性待验证。

## 2026-12-31 · M2-LA-11 家庭 NAS 真机拍照入箱通过

c0c8e4b 设备经 8744 家庭网关向 53189 提交照片，设备提示已保存，服务端返回 201。网页图片接口 200，JPEG 为 1920 × 1080。档案仅更新照片队列及版本，另一学生未变。已完成含照片的跨卷快照并核对字节。[家庭环境记录](FAMILY_NAS.md) · [备份适配](https://github.com/revercgy-hub/learning-accelerator/commit/0d0a7a7)。网页人工整理、实际画质和连续重拍另验，不计作已录入错题。

## 2026-12-31 · M2-LA-11 亮度、方向与取景更新

[亮度版](M2_LA_11_PHOTO_LIGHT_BOOT.json) 已采集到曝光目标 84、1080p 拍照成功、清理无错。早先一次蓝屏尚未复现，不能认定已根治。用户报告上传未确认和取景卡顿。

[最新固件 c0c8e4b](M2_LA_11_PHOTO_SMOOTH_BUILD.json) 使用三缓冲并移除取帧延时，主机 282 项通过。[真机记录](M2_LA_11_PHOTO_SMOOTH_BOOT.json) 确认固件启动、七区保护与原学习同步，400 秒观察窗口未采集到本版取景事件。刷新速度、方向、亮度和连续重拍待验收。正式照片服务未部署，待单独授权。

## 2026-12-31 · M2-LA-11 真机取景首帧

[构建](M2_LA_11_PHOTO_DMA_BUILD.json) · [刷写与启动](M2_LA_11_PHOTO_DMA_BOOT.json)。前版 CSI 启动时共享 DMA 中断申请失败。9ed4c53 固定相机与屏幕同核，主机 281 项通过。真机写入及七区保护检查通过，原配对与学习同步正常。串口确认 OV2710、stream_core=0、display_core=0 和 preview_ready=1。之后 Windows 全部串口离线，未采集到快门结果。画质、重拍、退出与正式上传另验。

## 2026-12-31 · M2-LA-11 关闭不兼容的自动图像处理控制器

[修订构建](M2_LA_11_PHOTO_FIX_BUILD.json) · [启动核对](M2_LA_11_PHOTO_FIX_BOOT.json)。1319bfa 已刷入，ROM 整包校验、七区保护、家庭配对和原有学习同步通过。主机回归 281 项通过。拍照与上传另验。

## 2026-12-31 · M2-LA-11 真机启动

[刷写与启动记录](M2_LA_11_PHOTO_BOOT.json) · f854ee0。高速读取分区表报错后使用 ESP32-P4 ROM，核对旧应用与回滚备份，仅写 ota_0，设备端整包 MD5 和 7 个保护区核验通过。串口确认新应用从 0x200000 启动、家庭配对已识别，连续 3 次加速器请求 HTTP 200。以上仅覆盖原有同步，拍照入口真机失败。识别 OV2710 后在 create_ipa_array 触发 Illegal instruction，禁止重新下发该镜像。正式照片服务未部署，后续应基于含最新教材补充的源码副本重新构建。

## 2026-12-30 · M2-LA-11 拍照录题 · 隔离验证

- [固件与家庭网关联调说明](M2_LA_11_PHOTO.md) · [加速器适配 fd52b1a](https://github.com/revercgy-hub/learning-accelerator/commit/fd52b1aaa7227f0903ff5e054cdcd7894280ec30)
- 设备取景、重拍、确认上传、按学生去重、网页待整理已实现。合成图经认证转发入箱，模拟网页保存后设备接口可读符合条件的单选题。
- 待验收项包括真机相机及屏幕恢复、网页交互、实拍清晰度、设备切换学生和复习。未上线、未刷机、未调用外部识别，沿用原有月历及复习逻辑。

## 2026-12-29 · M2-LA-10 月历与错题间隔复习

[加速器开发分支 0b6cfd2](https://github.com/revercgy-hub/learning-accelerator/commit/0b6cfd2) 记录共用逻辑。正式 NAS 保留现场已有的试卷、照片导入和家庭访问配置，使用现场源码适配相同改动。不得用开发分支整包覆盖现场。备份已验证。无需刷机。

- 月历沿用加速器每日达标条件。网页可点日期查看题数和卡数，设备显示当月达标日。正式网关两份授权档案各 4 次 GET 成功，31 位月历与当日达标状态一致。
- 启发刷题按北京时间当日去重，优先新题。每四个当日不同题目中，第四个优先安排到期错题。没有新题时先选到期错题，再选最久未练的普通题。网页试卷保留原顺序。
- 答错次日开始复习，首次到期独立答对后隔三天再练。第二次到期无提示答对自动标记掌握。答错重排。错题翻卡只读，网页手动重做仍遵守家庭原有规则。
- 加速器构建后运行 node scripts/verify-claw4.mjs。隔离验证覆盖跨日复习、重复提交、预载一致性、跨端记录、授权、并发、备份恢复、15 卡、20 题和 80 币。未向正式档案提交测试答案。真机月历显示和真实跨日操作待用户验收。

## 2026-12-29 · M2-LA-10 家庭设备同步

8744 已切换到正式家庭网关。旧体验实例暂停，旧记录和配对保留。自动回归不得向正式入口提交测试答案。参见 [运行说明](FAMILY_NAS.md) 与 [P4 构建证据](M2_LA_10_FAMILY_LIVE_BUILD.json)。

- 主机 281 项、后端 89 项及加速器 C++ 测试通过。两份授权档案的今日、闪卡、题目、错题共 8 次读取均为 200。未认证和越权请求被拒绝。
- 真机仅写 ota_0，整包 MD5 通过。写应用前后另外 7 个区域摘要一致。随后独立 USB 配对保存，设备挑战、认证、今日及名单返回 200。
- 仍需家长对照网页验收真机学习操作。正式接口月历已于同日补齐。未合并体验成绩，未发布。

## 当前专项 · 学习加速器在线联调

[启动指令](START_HERE.md) · [任务与验收](https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1) · [原交付报告](https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1#issuecomment-8109068250)

本轮基于 Claw4 096895f 和加速器 a6acf48，包含设备端 82d81142 和加速器 7cae568。[跨主机启动与测试步骤](FAMILY_NAS.md) 优先于历史启动说明。HOST 已通过家庭代理与加速器的跨仓授权联调。下一步用原配对设备完成 M2-LA-10 长稳与交互验证，动态名单已通过真机只读流程，继续验证断网、提交和正式身份网关。不要把验证代理连到真实家庭档案。

| 阶段 | 当前证据与后续安排 |
|---|---|
| M2-LA-00～07 | CODE 已整合。HOST 交付报告记录主机仿真、隔离联调通过。本次整合另复跑源码边界检查和 22 项基线、暂存测试，通过。 |
| M2-LA-08 | CODE / HOST 完成增量验证。回执锁、慢代理隔离、真实 LVGL 回环故障注入、万轮切页与回归见[报告](M2_LA_08_09.md)。 |
| M2-LA-09 | BUILD 通过。ESP32-P4 应用 5,129,744 B，ota_0 余 4,307,440 B。[镜像与布局核验](M2_LA_09_BUILD.json)。 |
| M2-LA-10 | DEVICE 已通过隔离在线同步与三页打开复测。恢复测试 NAS 后复现 taskLVGL 栈保护重启，`a7f7185` [修复包](M2_LA_10_DISPLAY_BUILD.json) 仅写 ota_0。用户确认首页、闪卡、刷题均可打开，180 秒无重启。见[真机记录](M2_LA_08_09.md)。待验收合成答题提交、进度保存与长稳。 |
| M2-LA-10 首页迭代 | Claw4 90707ea、加速器 0ea630e。四入口、合成学生切换、返回首页、周末试卷。HOST、隔离接口、[BUILD](M2_LA_10_HOME_BUILD.json) 已过。DEVICE 应用读回及绑定通过，交互范围见[记录](M2_LA_08_09.md)。 |
| M2-LA-10 大字与复习 | Claw4 1cffcd3、加速器 5122326。四个大触控区、音量与待机调暗、30 px 中文正文、只读错题复习。主机与隔离测试通过，[构建](M2_LA_10_READING_BUILD.json)及应用区完整读回一致。交互验收范围见[复测记录](M2_LA_08_09.md)。 |
| M2-LA-10 同屏与计时 | a517ccc。四选项自适应、返回来源页、今日获得及计时居中放大。HOST 通过。[构建记录](M2_LA_10_GRID_BUILD.json)与[设备核验](M2_LA_08_09.md)。 |
| M2-LA-10 预载与按键 | Claw4 94f55fc、加速器 894e2a8。成功回执带下一项，电源键短按聆听或中断，打卡排版修正及 Wi-Fi 设置。4G 仅说明，尚未接入。[构建记录](M2_LA_10_NEXT_BUILD.json)与[验收记录](M2_LA_08_09.md)。 |
| M2-LA-10 家庭授权 | [复跑与证据](FAMILY_NAS.md) · HOST 后端 89 项、V6 279 项通过。临时家庭验证名单交集、切换后读写隔离、错题复习、打卡待审、重复提交、缩权和撤权。NAS 合成学生切换接口 12/12 通过。DEVICE 仍待原配对真机交互复核。 |
| M2-LA-10 启动预载 | 4af4d87。HOST 279 项通过。[构建](M2_LA_10_WARM_BUILD.json)和[真机记录](M2_LA_08_09.md)。仅刷 ota_0，读回一致。原绑定正常，首次预载和后续刷新共 6 次 200，切换和提交待人工操作。 |
| M2-LA-10 家庭动态名单 | e9b5293。HOST 通过 C++ 名单、权限及回执丢失恢复测试，后端 89 项，V6 279 项，LVGL 万轮。[证据及复跑](M2_LA_10_STUDENTS.md)。BUILD 已过，DEVICE 尚未刷入。 |
| M2-LA-10 家庭隔离与短时离线 | b94d038。[联调、截图和构建](M2_LA_10_OFFLINE.md)。NAS 四档案授权、缩权、撤权与重复提交检查通过。原设备连新版网关 4 次 200。HOST 离线核对、13 步自动操作、万轮回归通过。普通版和诊断版已编译，首次构建时未刷写。 |
| M2-LA-10 诊断版真机 | 诊断版仅写 ota_0 一次，读回一致，七段保护区不变。[两轮自动操作](M2_LA_10_OFFLINE.md)均完成 13 步。未测试实体触摸、显示、真机提交或离线恢复。 |
| M2-LA-10 界面 | [设备首页与学习内页](M2_LA_10_DESIGN.md)完成 LVGL 改版，279 项回归与合成操作通过，普通版 P4 编译核验通过。3ce56d8 普通版已刷入 ota_0，完整读回一致，启动识别原配对，待实屏与实体触摸验收。 |
| M2-LA-10 时钟和月历 | [7aa87d4 已刷入并完整读回](M2_LA_10_DESIGN.md)，原配对有效。点选反馈后续优化已编译并通过主机验证，未刷入。实屏显示及触摸体验待人工确认。 |
| M2-LA-10 预载 | [错题预载和点击反馈](M2_LA_10_DESIGN.md)已完成主机验证。2026-12-29 已恢复刷入 8a2e12f，ROM 整包校验、原配对及学习同步通过。[长测服务](FAMILY_NAS.md)常驻，预载命中与操作体验待验收。 |

后续交付按 CODE / HOST / BUILD / DEVICE 分栏，附可追溯日志和未验证项。禁止据本次合并直接刷机或修改正式 NAS。

## 2026-12-08 一分钟语音闹钟真机单轮复测

用户对 USB 接入的 Claw4 发出一分钟闹钟口令，确认屏幕显示且到点实际响铃。COM3 只读采集于北京时间 21:55:01 观测到 `RINGER active`、8 次 `RINGER clip` 和停铃确认。本轮确认运行中的闹钟显示与可听响铃，当前设备固件身份和重启后持久化仍待核验。复测未刷机、未复位设备、未改 NAS 服务。证据和复跑命令见 [Windows 本地接管记录](V6_WINDOWS_LOCAL.md)。

## 2026-12-01 一分钟口语闹钟

用户报告“设置一个1分钟的的闹钟”无法执行。旧版在线解析返回重说时间的提示。修复 `c1f28eb` 支持省略“后”和重复“的”。合成普通话音频经 Opus 输入和 SenseVoice 转写得到“设置一个一分钟的等闹钟”，首次复测工具调用为 0。修复 `2fdc743` 增加该闹钟短语的转写变体，沿用原有时间范围、向上对齐整分钟及设备成功回执检查。

主机全量 277/277。NAS 隔离和正式实例各通过 13 轮，其中合成音频轮各产生一次设闹钟指令，验证目标时间后，模拟设备确认，两次均解码出 53760 个播报音频样本。运行镜像与部署回执匹配，回执 SHA-256 为 `53f1a0996e44280509dd744c0c3a4f0ec54b43aef3e3fd7e4627b94ddab1b8f4`。此次口令在实体设备上的保存与到点响铃待确认。

## NAS 开发登录

本机用 `ssh claw4-codex` 登录 NAS 部署账号。此入口使用七天有效的 SSH 专用密钥，支持非交互部署。2026-12-01 已验证新连接免密成功，另一个已过期的测试密钥被 NAS 拒绝。此次授权截至北京时间 2026-12-08 07:54:32。过期后在同一 Windows 账户运行 `& "$env:USERPROFILE\.ssh\claw4-access\enable-seven-days.cmd"`，输入一次 NAS 密码可重新授权七天。

## 2026-12-01 候选 15 真机反馈与语音闹钟

用户在 Claw4 上确认学习页关闭正常、小智对话正常。NAS 7443 的语音配置入口返回 200，7444 的独立合成 WebSocket 对“三加四等于几”答“3 加 4 等于 7”，收到 34 帧音频、4605 字节。COM7 观察到 speaking → listening。按钮和唤醒词各自触发的次数未单独记录。

用户报告设 7:40 的闹钟后屏幕未显示，到点未响。用“设置了7点40的闹钟”重放旧服务，收到泛化的重说时间提示。源码修复 `47e0a32` 识别口语省略的“分”，在同一会话内保留小时和分钟，追问缺失的日期和时段。用户补充“明天早上”后请求明日 07:40，成功播报仍校验设备回执。取消、超时和换话题会清除待确认请求。此处复现的是文本路由，用户当时的 ASR 文本与设备保存结果未采集。

主机全量 `py -3.14 -B -X utf8 -m unittest discover -s tools/v6 -p "test_*.py"` 通过 276/276，NAS 暂存目录运行同一闹钟专项通过 16/16。新版清单 SHA-256 `909f44c1e38343cafe7bb475e56b7df4d72b42517dd1fb2bbab7ea876e61c57f`。NAS 新镜像 `sha256:f14267dc62e0d34d35299003d9719b055bfb5bd7d5f16130112596dc1ae5ef02` 已上线，Docker 实际运行镜像与回执一致。隔离与正式服务各完成 10 轮合成 WebSocket 对话、Opus 解码及工具参数核对。“7点40”首轮触发追问、工具调用 0 次，补充“明天早上”后调用 1 次；设备拒绝过去时间的合成回执也已核验。`rollout.json` SHA-256 为 `229be959c27601e5c3aaebcdfd5ae144ec3be17ef29246a40670c8b83387afa7`。设备设置显示和到点响铃待真人复测。

## 2026-11-30 候选 15 学习页与对话入口

学习页触屏关闭在 LVGL 回调内立即隐藏面板，取消待确认任务仍由应用线程处理（`3e1ca43`）。待机时显示「开始对话」，连接未初始化时点击或识别到唤醒词会提示「语音服务暂不可用，正在重连」。离线唤醒提示后重新启用检测；响铃和用户打断时沿用原有处理（`8e612d3`、`4cdb837`）。

主机测试 274/274。720×720 LVGL 夹具调用固件关闭按钮回调，验证单次点击在业务队列执行前隐藏学习页。独立控制逻辑夹具覆盖待机点击、离线唤醒提示、响铃抑制、在线发起对话及打断后继续。界面字体覆盖 133/133 个目标字符。ESP32-P4 完整构建通过，配置与候选 14 一致。IDF 本次将 cJSON 直接列入锁文件；核对组件版本、来源、内容哈希、实际 Wi-Fi 编译路径及其本地文件清单均与基线匹配。

用户明确授权后，备份运行中的候选 14，只写 `ota_0` 应用地址 `0x200000`。候选 15 应用 4,984,992 字节，完整读回 SHA-256 `1b5821dcc5c9736e1396ff6543c2198dafe5ec1148273fd7e120723a9a3819b2`。分区表、启动选择区、唤醒模型核查区及应用启动前 NVS 校验一致。清单 SHA-256 `d514edf4ba9f0112ac4547d8e102209b04d5f3c652aa22b283adb9e58c00a684`，写入回执 SHA-256 `64938575c3342426503594e81d0187512d0d81292d2433a67789fc82e19ed605`。

真机启动 ELF 前缀 `2b81cdebe` 匹配，学习 UI 就绪。40.640 秒取得学习 HTTPS 时间，41.882 秒应用 1 条今日任务。语音配置连接记录退避重试。联调时 NAS 的 7443、7444 未监听，8744 通过 TLS 健康检查。屏侧单击关闭、离线唤醒反馈与服务恢复后的真人问答分别待验证。

## 2026-11-30 候选 14 与 NAS 服务恢复

COM7 枚举为 Espressif USB 串口，启动日志 ELF 前缀 `9f570ee89` 与候选 14 匹配。NAS 上次启动于 11-20，11-30 检查时 7443、7444、8744 均无监听。用已有数据库、配对凭据、证书和设备路由恢复了隔离家庭后端 8743（回环）及 8744（局域网）。NAS 两个入口的 HTTPS 健康检查通过，Windows 用配对 CA 独立验证 8744 返回 200。已配对测试设备重新认证，数据库记录已消费的新挑战，其过期时间为北京时间 20:44:29。当日家长接口返回 1 条任务。此次未验证屏幕显示、校时或触屏完成。

语音服务 7443/7444 仍离线，设备日志两次记录 30 秒重试。新更新包位于 NAS 的 `/vol2/1008/docker/xiaozhi-v6/alarm-daypart-20261130-01/`，沿用上一轮镜像、隔离验证及失败回退流程，新增时段追问两轮。NAS 核对 5 个输入的 SHA-256，与源码 `bfbd9a0` 的闹钟用例一致，清单 SHA-256 为 `11e20785852caa36bf61521a8fd2d9484c1872ce80b78f2727c2932e4eea7c7a`。尚未执行 Docker 镜像构建、上线探针或真人测试，当前 SSH 连接无 Docker 权限。

连接入口回归 `e7af887` 核验追问补全与学习指令打断。主机运行 `py -3.14 -B -m unittest discover -s tools/v6 -p "test_*.py"` 通过 274/274。

## 2026-11-30 对话式闹钟追问

核实 11-19 NAS 上线回执 `/vol2/1008/docker/xiaozhi-v6/alarm-dialog-20261119-01/rollout.json`，SHA-256 为 `7d698b3454dcfc5976b7197e6249c7c7fc15636fe0bc9b5682c277873e85ad87`。该回执绑定源码 `259ec8f` 和镜像 `sha256:17dace2e1a17c758a635ff2c7bc19288257accb7726d2d91444370008e6ae1f1`，记录隔离和正式实例各通过 5 个 WebSocket 合成轮次，覆盖相对时间、追问、设备拒绝和番茄钟。

11-30 复现用户说“设置明天七点半的闹钟”后仅回答“晚上”，NAS 解析器返回空结果。修复 `bfbd9a0` 在当前连接的 25 秒追问窗口内保留时间，回复“晚上”产生次日 19:30 的请求。取消、换话题、超时或已使用后均清除上下文。主机验证命令 `py -3.14 -B -m unittest discover -s tools/v6 -p "test_*.py"` 通过 273/273，NAS 临时目录独立运行 `python3 -B tools/v6/test_claw4_timer_voice.py` 通过 14/14。此修复当前为 `HOST_VERIFIED / NAS_UNIT_VERIFIED`，新镜像部署和真人语音验证待完成。

## 2026-11-19 候选 14 语音启动自动恢复

候选 `claw4-learning-v6-voice-recovery-20261119-14` 冻结源码 `e9eda2c93eed8c3d599e09cb25a5c313a919615f`。Sol 独立复审在 `347834e` 发现离线唤醒会关闭检测，成功恢复时仍处于待机，缺少重新启用检测的状态转换。修复提交在主线程成功初始化协议后恢复检测，并保留响铃与暂停对话的控制权。Sol 定向复审通过，V6 工具测试 267/267。ESP32-P4 整包构建通过，manifest SHA-256 `8f61a377a475f377ee0f4b269d31e412a8591a600c9d0ba596e6522fc3d4984e`，应用 4,985,440 字节，SHA-256 `14ca53fd25ef0c4552f0be80176b158ebafe0e0ae8dc98214d227abf3739bc10`。COM7 核对旧候选 13 后仅写入 ota_0，应用完整读回一致。分区表、启动选择区、唤醒模型取样及应用启动前 NVS 摘要写前写后一致。写入回执 SHA-256 `8bd39642b148cb39c7c21d76aa4515733e438f5b8ea7bf0ba01b8dbe5202ad47`。

真机自动测试通过。北京时间 19:54:03 至 19:55:33，仅隔离此设备到 NAS 7443 的连接 90 秒。一次 USB 复位启动，串口 ELF `9f570ee89` 匹配候选。三次失败后分别安排 2、4、8 秒重试。首次失败后进入待机，隔离中学习 HTTPS 校时成功。放通后同一启动会话于 19:55:33.541 完成语音激活。此后 30 次音频状态采样均显示唤醒检测与处理处于活动状态。112 秒采集中仅有一次启动身份，未见崩溃或看门狗标记。隔离命中 39 个包，临时规则已移除。串口 SHA-256 `2f7fd8a711249e4107f4b2ea4d0918b6db13d1a7b9e5ba202da141254038be60`，串口摘要 `e3c57c16c0877d1d7e1153766c07fb9e85ca65ddbd50cb039ef29dd430f25e6d`，隔离摘要 `73118b80c4ef8e0441c684d9b725c9f52eb0b6bedfaa42dd68e4e548dd0e1287`。

本轮仅做自动测试。屏幕实显、离线时说过唤醒词后恢复再唤醒、真人问答与可听播报均为 `NOT_VERIFIED`。正式 20 轮尚未开始，M0 及 M2.5 门禁沿用原状态。

## 2026-11-15 语音启动重连

候选 13 离线重启时向固定 NAS OTA 入口请求语音配置，首次连接失败后结束启动流程，首页停在「错误」，设备没有初始化语音协议。学习同步的校时与闹钟补响独立恢复。用户报告首页错误后，已在 NAS 可达时执行一次 USB 复位。串口 ELF `db936978c` 与候选一致，13.485 秒完成激活并进入待机，40.813 秒通过学习 HTTPS 校时。恢复串口 SHA-256 `6ceb8e902a9bf4ebaa9a120171e77b731e65b3cee4ab282507a2d207c7d27474`。

源码修复让同一个启动任务以 2、4、8、16、30 秒退避重新获取已限定的 NAS 配置。首次失败后进入待机并短暂提示「语音服务暂不可用，正在重连」，本地功能可继续使用。配置通过校验后由主任务初始化语音协议，恢复待机界面。已有固定地址校验、禁止 MQTT 回退与禁止升级的约束继续生效。V6 工具测试 267/267，从固定上游生成台架源码并完成 ESP32-P4 `application.cc` 交叉编译。此修复待统一镜像及真机故障恢复验收。

## 2026-11-15 M2 可信时间定期校准

配对候选从既有 NAS 专用 HTTPS 健康接口读取 UTC 时间。仅使用预配的 NAS 地址和 CA，校验 TLS，拒绝重定向、重复或缓存时间头、格式错误或超过 4 秒的采样。校准间隔 15 分钟，失败后 30 秒重试。现有 TimeAuthority 门限保持不变，失联时按本次开机上一次可信校准计算，冷启动无可信时间时抑制日历提醒。

候选 `claw4-learning-v6-m2-clock-20261115-13` 的冻结源码 `42f453b05527e029f9c4ed2bb5b1fd4e4dccb41b`，manifest SHA-256 `2c36be98a82ee5742d5a4554d9b0ba60365edfa51d5a543528910132f9371c95`，应用 SHA-256 `660bb0faf867edc53d3820ef0c619044a9c66155c85c560a7fdd8a7d699be436`。整包及镜像身份核对通过。V6 工具 266/266、TimeAuthority 14/14、C++17 HTTPS 时间解析与离线门限仿真通过。NAS 返回一条有效 UTC 时间头，探针摘要 SHA-256 `824df9034ee9498c18d176bbfbdfE8dfade9d6c7e559d6348c95ccbd06d46657`。

旧会话完成后，候选 13 仅写入 `ota_0` 并完整读回，分区表、启动选择区、唤醒模型取样及 NVS 写前后匹配。候选匹配的 USB 复位日志记录启动后 15.529 秒应用 1 条今日任务，40.854 秒通过 NAS HTTPS 校时，报告误差上界 1.331 秒。启动证据前缀 SHA-256 `98ec723257f396bab8ca4efeac7f56965bbf1a08a8e86ad586ea077310deff43`。

同一启动会话内，用户开启一分钟任务并确认倒计时暂停。串口记录两次操作成功与 2+1 条 ACK，NAS 序号 5–7 对应 `task.started`、`study.session.started`、`task.paused`。隔离 HTTPS 8744 暂停 90 秒，主机探针超时，设备记录连接失败，恢复后主机核验 HTTP 200。继续与完成确认发生在服务恢复后。串口记录恢复倒计时、触屏确认成功和 1+2 条 ACK，NAS 序号 8–10 入账，家长接口显示新增一条完成记录，实际专注 17 秒、暂停 1 次。串口 SHA-256 `4a1bf5689f6a36e585f89ad89753f28b3a7e1be7a519404fbf9edd867ee1380c`，NAS 摘要 SHA-256 `a7e8e0198f4cfb3a445fd91efddc7bc468cb7fb52cbef1a930f78d4d3a9ea238`。

**候选 13 真机补传验证通过。** 仅暂停学习同步的隔离 HTTPS 8744 入口 240 秒（09:32:25.242 至 09:36:25.242 UTC）。用户在暂停期间开始「离线专注练习」并触屏确认完成，屏幕提示已保存或等待同步，串口于 09:33:51.335 记录 `LOCAL_CONFIRM outcome=0`。随后在同一次中断中执行 USB 复位，09:34:21.860 的启动 ELF 前缀 `db936978c` 与候选 manifest 一致。触屏日志来自这次复位前的连续运行会话，设备复位后的串口日志包含启动身份。复位前后 NAS 最大序号均为 10。服务恢复后，主机以配对 CA 核验 HTTP 200，设备于 09:36:29.381 收到四条事件的 ACK。NAS 接收序号 11–14（`task.started`、`study.session.started`、`task.completed`、`study.session.completed`），家长接口恰好返回一条对应的已完成记录，实际专注 49 秒、暂停 0 次。

复位前后串口 SHA-256 分别为 `fee31a0455d38ea41b194a219b91b516535ad104b0ed8f8f779812e75b17ff55`、`2c999b6ae5a7241467fdd916d6e99c4c4715a6f2d724bfa0edd46ff9f9b17ed4`。串口时间线摘要 SHA-256 `db69cf31e3657905f7cf0bc2ccc9d49f5acf3ee70320e9ff437acb49f308d40b`，NAS 与家长端对账摘要 SHA-256 `dccf1bb151356b428cda161dadf43b751653132d3b3a565f3d6aad3cbcba096d`。

**候选 13 真机周期校时通过。** USB 复位日志绑定 ELF 后于 09:36:47.686 UTC 接受一次 NAS HTTPS 时间。后续串口采用只读采集，于 09:51:49.754 UTC 捕获下一次成功的 `TIME_BACKEND_ANCHOR`，报告不确定度 2345 毫秒。设备运行计时从 147888 到 1049972 毫秒，间隔 902.084 秒，与主机接收时间间隔 902.068 秒一致。两段采集之间关闭过串口；后段采集无复位或崩溃标记，归属依据是本轮未复位及两段时间间隔相符。后段串口 SHA-256 `47098bc3ce860f249ecf47320de8fd9ff32cc1ea1a1f920c253cf41e70e6337b`，校时摘要 SHA-256 `ff5dd7eeac1d01dfa7284fd16bf66169026475612a06cb200e2923d1c0459d3b`。

**候选 13 持续供电的手动闹钟：到点触发、可听重复响铃和触屏停铃通过。** 仅暂停隔离学习同步 HTTPS 8744（09:54:13.549 至 09:57:13.550 UTC），暂停时健康探针超时，恢复后以配对 CA 验证 HTTP 200。闹钟于 09:55:01.211 进入响铃，随后共记录四次 `RINGER clip`。对应板级统计有 53760 个 TX 样本、0 次短写。09:55:05.022 收到确认，09:55:05.711 退出响铃，后续采集无新响铃。操作者确认可以停止，随后补充确认重复响铃正常，更新了首次反馈。闹钟使用此前已校准时间，日志运行时间与前次校时证据相差约 11 毫秒，采集无复位标记。串口 SHA-256 `b5a6de399973d12407a08d105bf1aeb9f5b7d4f9bb172626e7326b6c9461dd37`，摘要 SHA-256 `568f77e250ddeda28ba1fefb8561d5dc5ef548002be8778dac452043efc88ba8`。

M2.5 离线冷启动已定位缺口：候选 13 的闹钟时钟适配使用本次开机单调计时与本次获取的可信时间；此轮隔离后，设备直到 NAS 连接恢复才校时并补响。持续供电时三个 NAS 入口同时不可用的到点响铃，以及独立于 NAS 的冷启动可信时间来源，仍待验证。学习计划提醒也需要接入持久化存储，当前学习页预览的提醒存储不接受写入。

物理断电验证首次采集 `NOT_VERIFIED`。主机在 10:10:12.589 UTC 检测到 COM7 拔出，操作者反馈屏幕仍亮。至 10:13:15.206 UTC 的采集截止，主机未重新识别 COM7，因此没有上电复位、固件身份、重新校时或闹钟恢复日志。USB 事件摘要 SHA-256 `901a226b81736e58999a7e522914aff01512277b712069f90af81b6b8e9f1cce`。拔线后仍供电的设备需要执行侧边电源键关机，并在供电恢复后采集启动证据。板级供电说明见 [Metalio 电源与电池](https://github.com/CloudZao/MetalioClaw4#25-power-and-battery-life)。

操作者随后确认可以关机并重新开机，印象中面板没有已设闹钟。COM7 恢复后做了一次只读采集，根据 106 条串口运行时间推算本次启动约为 10:38:29.96 UTC；配对 NAS 记录该设备使用了约 10:38:43 发放的认证挑战。后段采集未包含启动身份、校时或闹钟结果。若首次在 10:10 UTC 点了「1 分钟后」，闹钟应为 10:11 UTC，这次开机已超过现有 5 分钟补响窗口。超时行为与观察相符，是否成功保存及加载仍待带启动日志的受控验证。UART 摘要 SHA-256 `c5ac944c25d95cc15d10546171ca2da417f2a2e2a8753ed1ba3d3428c228489c`，NAS 摘要 SHA-256 `e2c014c51ad657e0a5cf1d26d8d9c33cb0790661591b473755167aae3aee56ed`。

计划设为 19:21（北京时间）的语音复测未设成闹钟。操作者听到设置失败。NAS 在 19:22:27 记录到包含「闹钟」但缺少目标时分的识别结果，运行中的命令解析器对该结果返回无匹配，直接输入原测试短句则匹配 19:21。收到语音时也已经超过目标时间。此轮未形成设备保存或断电恢复证据，后续以触屏设置并看到已设时间作为关机前提。NAS 脱敏摘要 SHA-256 `c50fb2a788f80a1de118bd2b8264b1377465abdd62bf3c1c7bca3889c9127816`。

**触屏闹钟重启恢复：操作者确认已响铃，NAS 在线。** 改用触屏「1 分钟后」复测，操作者随后报告开机后听到闹钟。按重连后 85 条串口运行时间推算新开机约为 19:45:01.28（北京时间），配对 NAS 于 19:45:16.237 发放并记录该设备使用了新认证挑战。用户操作发生在原串口窗口结束后，后续短采集核对了重启时间，未采到复位原因、启动 ELF、校时或响铃标记。本条记录覆盖用户观察到的重启后响铃，精确到点误差待验证。串口摘要 SHA-256 `287b7779bac63c17c9d81874cc4fbe4aececc6ba69b2dda9b12b9c3c1528746a`，NAS 摘要 SHA-256 `e8ba07787f719122389af70c92fc867d04510f54f95713120717e1fceb417b94`。

**候选 13 离线重启：隔离期间等待校时，保存的闹钟在校时成功后补响。** 19:54:47.515 至 19:58:17.545（北京时间）仅隔离这台 Claw4 到三个已配置 NAS 入口（OTA 7443、语音 7444、学习同步 8744），其他主机在隔离中和恢复后都能连接，学习健康检查 HTTP 200。规则计数分别为 13、0、21 个匹配包，期间未观察到设备主动连接语音。测试结束后确认临时规则已移除。

操作者确认关机前显示已设闹钟。USB 断开后被动重连，19:55:25.833 读到候选 ELF 前缀 `db936978c`。串口从应用启动阶段开始，芯片复位原因未采到。隔离期间串口无校时或响铃标记，操作者看到「正在等待校准时间」并确认没有听到响铃。恢复约 4 秒后，19:58:21.571 记录 `TIME_BACKEND_ANCHOR outcome=0 uncertainty_ms=1355`，121 毫秒后响铃启动。记录四次提示音提交和触屏确认，操作者听到响铃并确认已停止。该轮验证了重启后的闹钟记录保留与重新校时后的补响，离线重启期间到点响铃未通过。串口 SHA-256 `b71c0c749e7c32b2d493a0077ee16a8b0a874edd93593ea79634be929e886952`，串口摘要 SHA-256 `a33a47cd84605163d6167b66dd37b6acddfcce424d55e015464f7a526aa2b929`，NAS 隔离回执 SHA-256 `0247af1b5cefbf6592eb657c7f28e493f84aae722811eab085501a9d64ff2088`。

候选构建时，NAS 仅有既有会话的两条开始事件。用户随后在界面候选 11 上确认完成，NAS 接收序号 3 `task.completed` 和序号 4 `study.session.completed`，家长接口仅返回一条已完成记录。操作发生在上一段串口采集结束后，记录跨候选，不能用作同一候选的完整轮次。长时间留在进行中后才确认的记录，用于验证完成同步，不用于验证计时准确性。NAS 摘要 SHA-256 `671f5538eea64220ec5ad7e8a6fa24db00cca14ec88908def17ff3e99a0f7e7a`。M2.5 的冷启动真实时间来源与断电后响铃待验证。

## 2026-11-15 M2 今日任务启动与网络恢复

此前真机在获得 Wi-Fi 地址前发起请求，首次失败后等待约一分钟。今日任务现在等可信时间就绪再拉取。遇到传输失败时按 2、4、8、16、30 秒重试，恢复后按原 30 秒刷新，认证或协议拒绝沿用 60 秒等待。成功应用当天任务后记录 `LEARNING_TODAY_READY`，日志只含任务数。

候选 `claw4-learning-v6-m2-sync-start-20261115-12` 状态 `BUILT_NOT_FLASHED`，源码 `9bc8f77e2ab215acd23eb73d7c1e1289690a2961`，manifest SHA-256 `815e4259bf058c9e024949885ed9fe56ad88c68d7c31bcf8be77f78700bfb0f0`，应用 SHA-256 `6d3acbd5e3cd750fdf584043d9472422f825380666c4cb740c10bc9c86b2aa2e`。V6 工具 266/266，C++ 31/31、板级重试回归和 P4 接口检查通过。整包编译通过。首轮 Windows 命令行长度超限，使用响应文件传递原编译参数后从失败点继续。

NAS 确认上一轮设备发出的 `task.started`、`study.session.started` 已入账，家长接口显示该会话进行中。记录产生于当前界面候选刷入之前。隔离测试账号新增当天的一分钟练习，上一轮状态保留。Claw4 继续运行界面候选 11，触屏完成后的记录、断网重启补传及家长端对账仍待验证。

## 2026-11-15 Claw4 界面防重叠与大图标

学习和计时面板共用一个遮罩。同一时刻只显示当前面板，遮罩拦住背后的触控。响铃临时显示计时面板，确认后回到之前的页面。主屏状态图标使用 30 px 图标字体，放大表情和对话按钮，学习与计时使用带图标的大卡片。学习任务改为两张纵向卡片，给长任务名和选中标记留出独立位置。

候选 `claw4-learning-v6-m2-layout-20261115-11` 的源码 `93f35502838bbb25e5d387ec3ab47a8658fdfed6`，manifest SHA-256 `a96c5d4d410e70d1736d06bde8179f4cea39d0254d1ca83a9f06a5df6b46b453`，应用 SHA-256 `09161b297185399f76d83f84abc57e283f54fa8692f7d1967d81c2025c579d47`。整包编译通过，V6 工具测试 266/266，C++17 板级回归通过。720×720 LVGL 主机测试验证面板互斥、遮罩拦截触控以及关闭响铃后的恢复路径，结果摘要 SHA-256 `1296a5d0b30c0e5be4f359cc1ca303ca44a92b71ad8a125ff4bb49353683f258`。中文界面 130/130 字形已核对。

COM7 仅刷写 `ota_0`，应用完整读回一致，NVS 摘要与分区表、启动选择区和唤醒模型取样保持一致。重启后保留测试配对、学习及计时面板初始化正常，设备校时并进入待机。启动日志 SHA-256 `062c9dadad94bcc6a3d5b9ec4448d5d3b73d3ce9f206fa68f46348f2a6c56ef2`。实际屏显、触控和响铃体验待操作验证。

## 2026-11-14 Claw4 中文界面与排版

主对话、学习、专注计时和闹钟面板改用简体中文。对话按说话者区分气泡颜色，学习页突出所选任务和倒计时，计时页以独立按钮确认停止响铃。设备的内置示例任务显示中文，来自家长端的任务照原名显示。隔离 NAS 的一分钟测试任务改名为 `一分钟专注练习`，任务 ID 保留。

候选 `claw4-learning-v6-m2-ui-20261114-10` 的源码 `f358cdb2326df7dffb848c2ce7afd37e0b884179`，manifest SHA-256 `7055fbfa12b0328efc8f2e8906ef599d689b3bb3d4c782262da9243eb636aa88`，应用 SHA-256 `5e29ad340f087aa505dce395e379d1d874cc7cb9ca41cd10feb6807178f0ab9d`。主机验证 266/266，逐字核对中文界面 130/130 字形。应用 4,980,304 字节，整包构建完成，按设备实际 9 MiB 的 `ota_0` 校验镜像范围。

COM7 仅刷写 `ota_0`，应用完整读回一致，NVS、分区表、启动选择区和唤醒模型取样区写前后摘要一致。启动证据已绑定候选，保留测试配对，学习和计时面板初始化、校时和进入待机均通过，未见崩溃。启动日志 SHA-256 `d7123b1839dccf7b286c5be6d2684783bd481813b1251b638d1dbfdd09655e38`，实际屏显与交互待统一真机核验。M0、M1、M2 与 M2.5 的验收状态沿用已有证据。

## 2026-11-14 M2 测试设备 USB 配对与学习语音部署

候选 `claw4-learning-v6-m2-usb-20261114-09` 源码 `dbce9450643724b05e9342647b6c68f934f7e055`，manifest SHA-256 `49240f1811334a8f764b054659a2731cb6806d1955b71f666bd47b072dd0efb3`，应用 SHA-256 `e9151762c0af0ac4e1e1ad5f21df8db4d9840d255ab9db0636f8abfbfd2fcd1c`。冻结构建通过，V6 主机测试 266/266。测试构建只内置配对数据摘要。USB 发送前核对同一启动会话的完整 ELF SHA 与配对摘要。设备仅在无配对配置时开启 30 秒接收窗口，通过验证后只写 `learning_cfg/v6_pairing`，并调用设置接口读回。现有配对数据读取错误时停止写入。该测试配对键后续仍需经受审的正式配对入口迁移。

小智学习语音镜像已在 NAS 上线，镜像 `sha256:ad0d248886d97a105eb9605b2e9d83eea5457d40d8f909511587684ae12b15f7`，回退镜像 `sha256:1f997e2003988c0913ddc4b0df4f93b5b0f1be9bb62a12ff766651710cf494f3`。现有配置 SHA 与 7443/7444 端口保持一致，镜像只读加载单个合成设备配对。独立环境和上线后均通过番茄钟回执及普通问答至 Opus 合成测试（各 2/2）。部署证据 SHA-256 `1c86452f5a038a4805eef565d5506912784556f59840c77a8ad13f2731db18e4`。七条学习语音命令及真机 ASR、播报仍待设备证据。

COM7 仅写入 `ota_0`，应用完整读回与候选一致。启动前核对分区表、启动选择区、唤醒模型取样区和 NVS 整区摘要与写前一致。设备通过 USB 保存并读回唯一测试配对键；USB 复位之后配对接收窗口未再次开启，学习工具载入成功，前后两段均已校时且未见崩溃。NAS 测试设备已消耗的认证挑战从 1 增至 3，对应本次配对后及重启后的两次认证。启动时 Wi-Fi 获得地址晚于首次请求，约 60 秒后重试通过。烧录回执 SHA-256 `0f50786f1a3e9f1a454c391d8263321fa9adaafb7e75e565970d122689c17607`，配对复位证据 SHA-256 `fe46bf2c38999b8c6b695c7d5820ce57490cc3c2f8d83366bb46a8af75ecb564`。真机今日任务显示、触屏完成、补传、家长端对账及 M2.5 断电恢复仍待统一验证。已在合成账号加入一分钟任务 `Claw4 Touch and Sync`。M0 维持 `CHANGES_REQUIRED`，AP outage/recovery 保持 `SKIPPED_BY_USER / NOT_VERIFIED`。

## 2026-11-14 M2 局域网 HTTPS 候选

候选 `claw4-learning-v6-m2-lan-20261114-08` 状态 `BUILT_NOT_FLASHED`。源码 `e39bb900b172beae9a8ef014dbfa6fb34ca7f3b2`，manifest SHA-256 `5602f60b8fdd3f6b251d68a93fd1c750f6ddcf56033a34cfd878595ffa34ff38`，`ota_0` 应用 SHA-256 `c0ece5347ea265fdbe790969142920533e60a31a90ae19210635e471c6e892f3`，3,685,888 字节。ESP32-P4 整包构建及镜像身份核对通过，分区表和唤醒模型与 S-24 的构建输入一致。固件只对 `https://192.168.3.100:8744` 加载专用 CA 并校验服务器身份；保留原工具链证书配置，固件的证书有效期检查未启用。

NAS 合成实例通过局域网 TLS 1.2 证书验证，未加载专用 CA 时拒绝连接。8744 只提供设备认证、今日任务读取、事件上报及健康检查，家长管理与配对仍经本机 8743。合成探针确认认证、今日任务、跨账户拒绝、两批共 4 条事件、重发 2 条去重、ACK 4、家长端仅 1 条完成记录且专注 120 秒。探针摘要 SHA-256 `4f9bbbb11491f6983814789a0f4424cfe468989d4b45c6be81baf15ddd39ba73`。后端 81/81，V6 工具 258/258，家长 PWA 31/31，类型检查和前端生产构建通过。

此候选已由上方 USB 配对候选接续。局域网 TLS、合成任务和家长端记录验证仍以本节为准。

## 2026-11-14 M2 NAS 隔离 HTTPS 验证

铭凡 NAS 上的隔离实例在 `127.0.0.1:8743` 提供 HTTPS，使用独立 SQLite、仅测试用本地证书和 NAS 内生成的独立签名密钥及家长令牌。SSH 登录可用，该账号没有 Docker 操作权限，因此实例运行在独立 Python 环境。小智的 7443、7444 继续监听原端口。

状态 `NAS_LOOPBACK_HTTPS_VERIFIED / DEVICE_PENDING`。后端测试 80/80。通过 HTTPS 核对证书、配对和认证，示例令牌及重复挑战返回 401，跨账号任务读取返回 403。4 条新事件入账，重发最后 2 条得到重复回执，ACK 为 4。NAS 后端进程重启后，家长接口仍返回 1 条已完成记录和 120 秒专注时长。合成探针摘要 SHA-256 `0ab24ddc9b50371c96e8197c3e03d821cd0c5373acf6f0976fe9e19876bb4934`，部署源码归档 SHA-256 `177e3b3fca9760dbb79d9a0b315d9d286ceeaab7ca3d6d7ff9e97cccb01e6447`。

局域网 HTTPS 已在上方候选中补齐。此处记录的是仅本机监听的部署和进程重启证据。

## 2026-11-14 M2 学习记录补传固件

配对设备从本地持久队列每次取最多 8 条连续事件，复用今日任务的 HTTPS 后台任务上传。应用线程只清理本批中经身份和序号确认的连续记录。网络失败和重启保留原事件编号，无法解析的回执不参与清理。序列冲突保留待传记录并在学习页提示。

候选 `claw4-learning-v6-m2-sync-20261114-07` 状态 `BUILT_NOT_FLASHED`，源码 `3d873b78bc28368f136940b3b5af48ee4ba03729`，manifest SHA-256 `0247010190126b8e635886b5ef6f66d3cebbcbc769c9be1a22bcbef0f3114646`，应用 SHA-256 `bc2db4c67295f70cbf5b678dec1ccf3d471c35fc7f292d387e8cb62862c22b4e`。整包编译及镜像身份核验通过，分区表与唤醒模型与前一候选一致。

C++ 10/10、V6 工具 257/257、后端 79/79。虚拟设备模拟断网和重启后待同步队列从 2 条降至 0。合成后端按固件实际顺序分两批发送并重放，确认 4 条新事件、4 条重复事件，ACK 为 4，家长端仅 1 条已完成记录且专注 120 秒。待部署配对 HTTPS 后端并用同一镜像核验真机记录补传、家长端页面与 M2 Gate。M2.5 的可信离线时钟和提醒仍待验收。

## 2026-11-14 M1.5 认证今日任务接入

配对固件用既有设备挑战认证，经校验服务器证书的 HTTPS 拉取已绑定账号的今日任务。同步工作放在独立任务，应用线程核对日期、账号、任务字段和持久化结果后再更新学习页。任务页保留专注倒计时和触屏完成确认，任务卡显示实际标题并支持翻页。没有有效今日快照时，语音无法查询列表或开始新任务。当前固件和合成后端按 Asia/Shanghai 核对日期。

候选 `claw4-learning-v6-today-study-20261114-06` 状态 `BUILT_NOT_FLASHED`。源码 `16290fb1784615c9689c2ecc33a40ff28b40e55f`，manifest SHA-256 `357609451ea21356155baa43bbc737579c30be3f3cc13cac95016cc94ed33c0e`，应用 SHA-256 `4100d5615cc28ba7342dc6d1246f65e6a23b94a29e057ff669c0377334d24266`。整包编译通过，分区表与唤醒模型和配对候选相同。C++ 10/10、V6 工具 257/257、后端 79/79。合成配对探针读取本账号成功，另一账号返回 403。

待配对 NAS 的真实 HTTPS 端点和测试设备、确认语音回执与实机排版，之后核验 M2 完成记录上报和 M2.5 提醒。未部署新镜像或刷写设备，也未写配对凭据。

## 2026-11-14 M1.5 配对会话与固件构建

NAS 使用 `CLAW4_LEARNING_PAIRINGS_FILE` 指定的本地配对文件，设备从既有 `learning_cfg` 读取配对数据。NAS 发送随机挑战，核对设备在当前小智连接上的签名，才使用该连接的设备会话编号签署学习指令。连接重建或设备重启后重新生成设备会话编号，旧语音确认失效。设备配对模式与本地示例使用独立存储。

候选 `claw4-learning-v6-paired-study-20261114-05` 状态为 `BUILT_NOT_FLASHED`。源码 `7b84d0f5ad94c159ab49e94caabc8d5854963077`，manifest SHA-256 `246696571d4b51706b2d73f6878ff27a273a2b05794b5dcd1ec720d73a604d12`，镜像 SHA-256 `b60b8217aa47bfb31a31f8679714bcde93335fb67eedf1d1cbfc70c9046c46bd`。ESP32-P4 整包构建通过，分区表和唤醒模型与历史合格构建一致。C++ 10/10、V6 工具 257/257，小智固定版本的相关源码补丁均通过语法检查。

待接入真实任务快照和学习提醒、准备一套合成配对、统一部署及真机验证。没有任务来源时配对页显示等待任务。本次未写入 Claw4、未部署 NAS、未写入配对凭据。

## 2026-11-14 M1.5 NAS 语音入口接线

小智 v0.9.6 的最终语音识别透传明确来源标记，学习分流在普通 LLM 对话前完成。文字入口、唤醒问候和模型递归均不能提交学习指令。学习回执在播报前复核当前语音轮次和配对租约，仍在同一轮但租约已失效时只播报未确认。番茄钟、新闻与普通对话路径通过隔离回归。

状态 `SOURCE_ROUTE_VERIFIED / PAIRING_PROVIDER_PENDING`。V6 工具 256/256。NAS 构建配方对三处小智源文件做精确哈希校验，通过本地固定源码的补丁与语法验证。来源及输出摘要 SHA-256 `eb58fc49e7454db385159f0c7b01ff227f099457e651aedd7f09febf39b995df`。分流仅在连接持有受信配对解析器时启用。设备配对会话、NAS 配对解析器和真实任务快照接入待完成。当前 NAS 未部署新镜像，Claw4 继续使用本地学习预览。

## 2026-11-14 M1.5 学习请求与回执校验

设备和 NAS 适配使用 HMAC-SHA256 校验请求及回执，绑定配对设备、学习账号、会话、请求编号、命令和有效期。设备 MCP 适配在 Application 任务执行，使用 runtime 提供的当前配对会话与可信时间。NAS 适配复用现有 MCP 等待和超时处理，校验回执后才生成固定播报，已中断的语音轮次停止播报。旧完成请求在同一运行中的会话内不能重开已取消的触屏确认。

状态 `HOST_VERIFIED / P4_OBJECTS_VERIFIED / LIVE_WIRING_PENDING`。C++ 10/10、V6 工具 253/253、ESP32-P4 三个编译单元通过。合成配对测试覆盖回执篡改、作用域错误、请求过期、完成取消后重放和语音轮次中断。当前学习预览仍使用本地示例账户。待把真实配对及会话失效事件接入设备运行时，在 NAS 的 ASR final 接入分流，并接通任务快照和已展示提醒来源。待统一构建、NAS 部署和真机验证。

## 2026-11-14 M1.5 语音重试与固定播报

设备核心把语音开始、暂停、继续的请求回执与任务状态和业务事件在同一事务保存。重复请求在有效期内返回原结果，重启、丢失回复或再次切换状态也不会重复执行。相同请求编号但内容变化时拒绝，回执窗口满时返回 BUSY。此前保存的状态可读。触屏开始、暂停和继续直接走原事务，完成仍要触屏二次确认。

NAS 模块识别七条明确的中文学习指令，使用设备返回的请求编号核对固定播报，语音完成只提示去学习页确认。主机 C++ 10/10、无异常模式持久化编解码测试、V6 工具 250/250、ESP32-P4 六个相关编译单元通过。待接入经认证的 NAS 到学习设备通道、今日快照与提醒来源。此检查点未生成新镜像，11-14 本地学习预览仍供统一真机测试。

## 2026-11-14 学习页固件预览

主屏右上角的 `Study` 打开学习页。浅色圆角任务卡、大号倒计时和进度条展示两项本地示例任务。触屏支持开始、暂停、继续和二次确认完成，完成记录保存在独立 NVS 命名空间。专注到期时设备空闲且无闹铃，播放一次本地提示音。原有对话控件与 `Timer / Alarm` 保留在同一镜像。

候选 `claw4-learning-v6-local-study-20261114-01`，源码 `0d666a377ccb43a90a681909c153ecedc08930b1`，manifest SHA-256 `a48b9dce247db318d171f207e191f254bce590fcee641d2cc2d98154dbba7501`。ESP32-P4 整包构建、C++ 10/10、V6 工具 246/246、无异常模式持久化编解码测试通过。备份旧应用后仅写 `ota_0`，完整读回 SHA-256 `0cc1db4111f807eb9ad9751f1c5dd7102eb5207e2b878622dd087dd0b8d20e07`，分区表、启动选择和唤醒模型抽验区读回一致。

状态 `FLASH_READBACK_VERIFIED / BOOT_VERIFIED / USER_UI_TEST_PENDING`。40.093 秒启动采集匹配 ELF，学习及计时组件就绪，校时成功，进入待机，崩溃标记为 0。启动摘要 SHA-256 `c5ad0d774cac275ba4fb93d76bee2726b16290424460a4d0e9f4a94394d16a42`。待统一验证屏幕显示、触屏操作、记录重启保留与提示音。M1.5 认证语音接线、M2 家长端同步与 M2.5 离线日程提醒仍待实施和验收。

## 2026-11-13 M1.5 固件先行开发

用户要求先开发 M1.5、M2、M2.5 固件。首个检查点实现七条学习命令的设备侧业务入口，复用 Coordinator、Focus 计算和 ReminderCore。仅接受运行时提供的会话绑定，限制任务作用域和有效期。语音完成只创建待确认项，触屏提交前复核学习会话、任务版本与状态。持久化失败返回失败，启动后不会继承旧的待确认项。

该检查点状态为 `CORE_CROSS_COMPILED`。ESP32-P4 交叉编译通过，C++ 主机测试 10/10（包含同步恢复和后端会话），V6 工具测试 245/245。随后在 11-14 本地触屏预览中接入业务核心。待接入可信语音会话、持久化命令去重与固定语音结果。M2 的真实家长端同步、M2.5 的真机断电恢复与日程提醒声音仍待实施和验收。摄像头错题本与学习记忆待核心功能总验收。

## 2026-11-13 S-33 S-32 播报后静默与继续提问

使用已刷入的 S-32 应用，USB 重启采集 222.156 秒，ELF 前缀匹配，未见崩溃或 I2S 读取失败。操作者确认数数播报后无自行接话，第二问正常。设备记录到一次唤醒、两次提问和回答，第二问的字幕标记包含正确答案。数数播报结束并回到聆听后 53.305 秒收到下一条识别，第二次回复后又观察 104.391 秒无新识别。两问属于同一次唤醒，回环观察仅覆盖本次窗口。

日志工具新增脱敏的播报后聆听时长、首条识别时间及打断按键计数。245 项工具测试通过。安全摘要 SHA-256 `266c0f56258ad3a5b20effa8406c71c552d8921eed5c7bea21b3be2499e075ef`。

状态为 `SILENCE_AND_FOLLOWUP_OBSERVED / FULL_PREFLIGHT_PENDING`。下一次独立唤醒、播放期近端说话、AEC 效果、heap/PSRAM 与服务版本绑定仍缺证据。现有预览采用轮流说话和按键打断，不能据此验收语音插话。正式 20 轮尚未开始。

## 2026-11-13 S-32 对话打断与继续

主对话页在播报或聆听时显示 `Interrupt`。按下后停止当前回复、清理待播音频并结束当前会话。按 `Continue` 建立语音会话并直接开始聆听。操作者确认真机打断后停住，继续后能正常回答。

S-32 候选 `claw4-learning-v6-timer-preview-s32-20261112-01`，源码 `56c6e1adcdbff83e3858398d1318169f9523ff14`，manifest SHA-256 `bf9be78d186d08a239a05631de0e640ef7aaa7fc0d309fc8b7e4fe516c1612d7`。244 项工具测试和完整构建通过。仅写 `ota_0` 应用，完整读回 SHA-256 `0adfee74dbd2093282177363a1c15a76d72cece666a2e6209c5fc20299a4cdd0`，保护区读回一致。

160.046 秒启动采集核对了候选身份、界面就绪、校时及待机，崩溃标记为 0。采集窗口未记录按键或对话事件，本次交互结果来自操作者确认。安全摘要 SHA-256 `8cd6bbe573baad8a609f34c65c3cd7385d2cd2c63999ce6776068a67d42eff3a`。正式 M1 语音预检及回环验证另行记录。

## 2026-11-12 L-43 实时新闻问法修复

操作者报告无法查询实时新闻。NAS 当时可访问中新网 RSS，已核对有北京时间当天标题。真机识别得到「给我看看今天的新闻」，旧规则未匹配，交给普通问答。修正后该问法及「实时新闻」「请联网查一下实时新闻」等完整短命令路由至固定 RSS。天气与普通问答继续通过既有路径。

源码 `bd9453a8d8e1d3971a42be38c1c2b83aa9820f55`，正式镜像 `sha256:1f997e2003988c0913ddc4b0df4f93b5b0f1be9bb62a12ff766651710cf494f3`。本地 244 项工具测试通过，隔离与正式服务各通过 10 项 WebSocket 回归与 5 项回采接线检查。两种新闻问法都返回当天标题和可解码音频。OTA HTTP 200，发布预期 WebSocket 端点。正式安全证据 `evidence/news-routing-20261112-01/active-ws.json` SHA-256 `0470521b23dcf5eb1012ec87b33c5fde1cf51dc7622d328049a01f05f7794c5b4`。真机复述待核对，M1 验收状态不变。

## 2026-11-12 S-31 主对话界面与播报回环

主界面增加圆角状态栏、表情卡片和对话卡片，以淡紫与薄荷色区分用户和小智。状态、待机时间和对话反馈放大，保留现有中文字形和长回复滚动。预览语音改用轮流说话：播报时停止拾音与唤醒，输出播放队列排空后恢复聆听。当前预览不能在播报中插话。

S-31 候选 `claw4-learning-v6-timer-preview-s31-20261112-01`，manifest SHA-256 `bea61604cd95c2dfa7f8aa6ecb8a1cae6cc203af10a66b7daf3a1cee02742259`，应用 SHA-256 `c47bd3a196eb182dc1cfea331b48d8541dda76f56d85a63d3e062b958519bf3f`。工具测试 244/244，ESP-IDF 构建通过。

应用已写入并完整读回，分区表、启动选择区和唤醒模型前缀读回一致。启动 150.015 秒采集核对了 ELF、界面就绪、校时和待机，崩溃标记为 0，窗口内无唤醒或对话。安全摘要 SHA-256 `af32546b7b55a0e232a93efae743acc480a160b66a7a3b20ddeef588077a9f8e`。等待操作者验证新界面和两次连续提问，语音回环及 M1 预检保持待验证。

## 2026-11-12 S-30 计时面板与番茄钟复测

计时预览面板新增大字号倒计时、进度条和清晰的专注、一次性闹钟分区。专注区有 1、5、25 分钟预设，暂停按钮随状态切换为继续。响铃时面板自动打开，底部显示全宽红色 `Stop Alarm`。

S-30 候选 `claw4-learning-v6-timer-preview-s30-20261112-01`，源码 `b72ef6c3a8b04c4924ae4742341207ecf234e04e`，manifest SHA-256 `4a3f761ae01b9020ba5a3adb64eee97c1650fda0dd721f4e85be811a512ed2bf`。工具测试 244/244，ESP-IDF 构建通过。仅写 `ota_0` 应用，完整读回 SHA-256 `9e8c64b470e8295566d37114785cc06b709519d5904400b21b5a6b160ebeebe9`，保护区读回一致。启动采集核对了候选 ELF、计时界面、校时及待机。

真机用 1 min 预设从开始到到点 60.386 秒，确认前 6 次播放请求，确认后 33.562 秒内为 0，随后成功识别唤醒。操作者确认三步正常，并报告普通语音会话仍出现回环。安全摘要 SHA-256 `6a51426eb9468f897532630dafe5c53cefd5d85fdfe9fc58609f456fffb465a7`。普通对话回环和正式 M1 预检仍待闭合。

## 2026-11-12 S-29 到点重复响铃与确认

操作者补充 S-28 曾听到一声短提示，要求改为重复响铃并按键确认。番茄钟和一次性闹钟到点会打开计时面板，重复播放两声一组的铃声，直到点红色 `Stop Alarm`。如有当前语音会话，响铃会先结束该会话；最后一段本地音频播完后恢复唤醒。一次性闹钟在确认后记录为已处理，保存失败时自动重试。

S-29 候选 `claw4-learning-v6-timer-preview-s29-20261112-02`，源码 `5e0b2437e268d18ddf81c18ca20442b281e3655a`，manifest SHA-256 `db7aae0d631e166044d09dd42e1ef5ea5b8206ac4921776699c102b085415049`。工具测试 244/244，板级 C++17 严格警告测试通过，ESP-IDF 构建通过。仅写 `ota_0` 应用，完整读回 SHA-256 `327b9ff9b5a2cb936c1de2e83527d1dc57dddc7b6f47ee3a82fb356ed056a8b2`，保护区前后读回一致。启动日志核对了 ELF、计时界面和校时，并观察到待机。

真机通过触控 Alarm +1m 复测。操作者确认响铃和按键停止正常。设备记录确认前 9 次播放请求，确认后 29.9 秒内为 0，崩溃标记为 0。安全摘要 SHA-256 `220701d1d363bfc44a8123ce612061c0bba4280be4c087482fec2e44a85bacc8`。番茄钟到点、在语音会话中抢占和确认后的重新唤醒保持待专项真机验证。

## 2026-11-12 S-28 计时提示音与语音回采修复

S-27 真机交互：语音指令已下发，设备因已有计时而拒绝启动；操作者取消旧计时后，触控 5 分钟可以倒数，结束后未听到提示音。同一交互窗口观察到一次 NAS 归一化 ASR/TTS 文本完全匹配，间隔 2.293 秒，结合操作者报告记录为回采观察。旧提示音在语音忙时有超时丢弃路径；当前记录未绑定确切到期时刻，不能认定该路径就是本次无声的原因。

- NAS：先修正已有计时的提示（有有效数据时给出剩余时间，建议手动取消，保留旧计时），再上线本次回采防护。仅在同会话、当前语句关联、确实发送 Opus 包、采集时段与近期发送重叠、文本完全匹配时拦截；其他内容继续处理。集成源码 `f7b96e97aad6a3923b6e4830d74f0d06fc653644`，正式镜像 `sha256:e054664a6c19393aa0a9b4a4e592396ea73a3e7bd992b9db403866ef8ea1a25e`，重启计数 0，配置 SHA 不变，OTA HTTP 200 且公布预期 WebSocket。隔离及正式服务各通过 5/5 模拟 ASR 接线用例和 8/8 合成 WebSocket 用例。安全证据 `evidence/timer-echo-20261108-01/`：`active-echo.json` SHA-256 `49d7df4f53c4a8aa988a1d643a68d5a8d11bb61c7122fce6d3ee7b6752b85758`，`active-ws.json` SHA-256 `b8b10a60cd1114b6b541e5e97796d1075cc99105ad6cd75fca253f7a9a1e7bd0`。发送记录不证明设备扬声器实际播放，服务防护也不等同于物理 AEC 验收。
- 固件：语音或播放未结束时，番茄钟和闹钟提示分别最多延后 180/300 秒；记录等待、发起播放和过期，避免同时发起两种提示。主机 C++17 严格警告测试通过；工具测试 244/244。候选 `claw4-learning-v6-timer-preview-s28-20261108-01` 从相同集成源码构建，manifest SHA-256 `089696c637df2d6311074385eebf81859df6065a787d76bc19f8f7c037928e7c`，应用 SHA-256 `9de54fa7b0810e58b1db31d4999fcc6898dc849de49869c3bd6cbda50ea61548`，ELF SHA-256 `f0e163e4578d771a0b7d1e2aed1e3352c5ef14fd12d63d5c6b5ea1bced43fbb6`。提示音日志标记已在成品中核对。首次构建完成时 COM7 未枚举。设备测试依次覆盖待机到点响铃、语音结束后的延迟提示、安静播报期间无自行接话。

2026-11-12 Claw4 重新连接后，S-28 应用写入 `ota_0`，完整读回 SHA-256 与上面的应用一致。已校验原应用回退备份，实机分区表、启动选择区和唤醒模型前缀的前后读回一致。写入记录 SHA-256 `8bd9680764b7c79c8defd574c2706712b05f9dcd9597c18142b58dd88e31d4d9`。USB 重启后观察到匹配的 ELF 标识、计时界面就绪、校时接受和待机。

操作者用语音启动一分钟番茄钟，确认屏幕倒数，到 `00:00` 未听到提示，并报告设备持续自行接话。真机在语音未结束时记录 `FOCUS_CUE deferred`，约 149 秒后回到待机并记录 `FOCUS_CUE queued`。随后完整音频采样窗口记录了 15,104 个 TX 样本，操作者未听到补播。实机提示音听感 `CHANGES_REQUIRED`。NAS 同窗记录 18 条 ASR，其中 3 条较长识别是近期播报文本的子串，完全匹配防护未触发；子串关联是排查线索。语音回环实机复测 `CHANGES_REQUIRED`。启动至交互连续记录 336.204 秒，安全摘要 SHA-256 `8dcb246bf0bdff8658bab29f112e8cdd789d98dbbd284be0af48c3a708968e6b`。

AEC 保持 `NOT_VERIFIED`。M0 `CHANGES_REQUIRED`，AP `SKIPPED_BY_USER / NOT_VERIFIED`，M1 Preflight 未通过，正式 20 轮 `NOT_STARTED`。

## 2026-11-08 S-27 闹钟与番茄钟真机预览

用户批准在 M1 验收前进行此项预览。S-27 独立应用提供屏幕 Timer / Alarm 入口、5/25 分钟触控预设、语音指定时长、暂停/继续/取消、一次性闹钟及到点提示。计时使用单调时钟，闹钟使用设备接收的 NAS UTC 校时和北京时间，预览最多保存一个待响闹钟。语音确认使用当前设备回执。

设备候选 `claw4-learning-v6-timer-preview-s27-20261108-01`，源码 `9e90e43d6c9bea880cdf0c9a359a8634ece06385`，manifest SHA-256 `c630f07bbc5a1c76da2326a4110ea4b704ce3ee4a5a8fb3a67536269d3bc93f8`。应用仅写 `ota_0`，完整读回 SHA-256 `52c3e678a4025497eadaf1401f3bc0fd297d15afbe625b6b11ba8b1689848448`，回退备份已校验，分区表、启动选择区和唤醒模型前缀保持一致。USB reset 后连续采集 240.077 秒，观察到唯一 ELF 锚点、计时界面初始化、校时接受和设备待机，崩溃标记为 0。启动摘要 SHA-256 `6908cf714ed70f54a492e3549004611b6e3eb57dfe676c8ca5cac7c567176c11`。真机触控、语音计时和到点播报待操作者验证。

NAS 源码 `2ade5879e1c27cf5a971fd79d1b848acc321618d`，正式镜像 `sha256:16f4ac8cd91fb014a89b0e5e4e876849ddd29da1bb80b7bec34907e7337d5314`。隔离及正式服务各通过 6/6 合成 WebSocket 用例，覆盖模拟设备回执、未校时、不支持工具、天气与普通问答。工具回归 235/235，Board C++17 严格警告构建及测试通过。预览证据独立记录，M0 `CHANGES_REQUIRED`，M1 正式 20 轮 `NOT_STARTED`。

### 语音启动复测与 NAS 同音容错

操作者报告语音启动后未开始倒数。本轮实际识别文本为「开始一分钟番茄中」，原规则将它送入普通问答，没有收到设备启动确认。修复 `c9dea009afc0ca680b3a70348823082688d44462` 只在完整计时命令中识别「番茄中」。主机测试 236/236；隔离和正式 NAS 各通过 7/7，包含同一识别文本下发 60 秒计时、收到模拟设备回执、普通问答和天气。正式镜像 `sha256:62e1e8c518fcad680dc6c890351f73aaa0931039739f2f4e4169310f29261ba6`，正式安全证据 SHA-256 `70bd1cff7aca8359d86d712f972cbadd1beafce72aa19b650d3851a48541ec75`。修复后的真机倒计时和到点提示待复测。

## 2026-11-08 L-40 闹钟与专注倒计时（HOST_VERIFIED）

用户要求增加闹钟和番茄钟。主机侧复用 Focus 的单调时钟剩余时间，输出 `MM:SS`，暂停时稳定、到期显示 `00:00`。首版倒计时绑定学习任务。一次性手动闹钟通过既有提醒存储设定和取消，只有时钟可信且保存成功后才返回成功。显式设定的闹钟按设定时间评估，学习提醒继续遵循免打扰策略。断电重启后的主机仿真验证了记录恢复、未校时抑制和重新校时后的触发。真机屏幕、语音命令、RTC、存储适配及提示音待接入；M2/M2.5 阶段门禁待放行。

主机源码 `309c19efb0b9234e8de1243457b1ab9395e49371`，闹钟提交 `3a5be2a`。C++17 `-Wall -Wextra -Werror` 构建通过，V6 CTest 6/6（164 用例），工具测试 223/223。

## 2026-11-08 L-39 NAS 实时天气与新闻（NAS_SERVICE_VERIFIED）

用户授权增加实时天气和新闻。服务在既有语音会话中处理常见城市的当前、今天及明天天气，并播报中新网当日最新至多三条标题。天气请求仅使用预设城市坐标，新闻使用固定 RSS 请求。缺少支持的城市或数据源失败时有明确提示。集成源码 `fafc8ce9aee3410e02b9f0cd41a00c69e9414547`，本地 V6 Host `223/223`。隔离及正式 NAS 各通过 `6/6` 合成 WebSocket 文本到 Opus 用例，覆盖当前天气、今天、明天、新闻、城市提示、普通算术。正式镜像 `sha256:06d26d826107edc2e4ecd1a0bf07367b354c66d81328e9836438f650748e370c`，容器 `aa6bd98417a4d39449c10af8667fa335c51764f3d062f67b47b25a1b37682a5c`，restart 0，配置 SHA `e56859eb205c6124c66cc30275d643556c9666e66ec2ceaa1ae4f4f55f344911`，OTA HTTP 200 / WS 端点核对通过。正式测试证据 `evidence/live-lookup-20261108-01/active-ws.json` SHA-256 `4c5ec42f96fd83909d285165cce263bd48e2b619505080aa71fd5adbdca49660`。真机 ASR、扬声器和设备轮次仍待验证。M0 `CHANGES_REQUIRED`，AP `SKIPPED_BY_USER / NOT_VERIFIED`，Preflight `0/2–3`，正式 20 轮 `NOT_STARTED`。 [部署与回退](../../deploy/v6/xiaozhi-nas/README.md#live-weather-and-news)。

## 2026-11-08 L-38 NAS synthetic voice-flow evidence

Root's isolated synthetic WebSocket/provider observations and S-26 static source audit are documented in [L-38 report](V6_M1_NAS_VOICE_FLOW_REPORT.md). `listen.detect` bypasses ASR but still enters same-session Dialogue/Ollama/TTS; TTS FIRST is a control marker, not actual Opus arrival. The first fresh-blue LLM dialogue lacked a system message and returned 200 characters before client timeout; other six initial cases had the expected prompt. This supports a first-turn prompt-readiness hypothesis only. Count segmentation split the first `1`; slow second Edge TTS took 15,785 ms with three failed attempts, while fast second took 2,576 ms without retries. S-25 exact-text/hash reclassification found zero outer retries on both historical segments, so the isolated retries do not explain its 11.989643 s interval. Initial literal-suffix blue exactness was 0/3 for baseline and candidate; directed V2 was 2/3 (fresh and after-theme passed, after-count failed), with violet/explanation/arithmetic controls passing. Safe summary SHA-256 `58a20b705db69b34fb2780e0bad9cb9d25c97c3b752d97e0101f0d0182b04179`. No live production change, device test, AEC claim, or latency claim. S-24 DEVICE remains as S-25 records; M0 `CHANGES_REQUIRED`, AP `SKIPPED_BY_USER / NOT_VERIFIED`, Preflight `0/2–3`, formal 20 `NOT_STARTED`.

## 2026-11-08 S-25 S-24 真机回声诊断

S-24 已 app-only 写入 `ota_0`，完整读回与候选一致。实际分区表、启动选择区及目标模型镜像范围读回一致，写前完整扇区备份已验证。连续采集 371.705 秒，确认 ELF、NAS 端点及 357 个配对音频窗口、351 个 AFE 快照。安静数数首两段 NAS 发送标记相隔 11.990 秒。插话复测精确识别受控短句且 ASR/LLM 哈希匹配，操作者报告答复偏离指令。观察到参考信号可用及一次回复期间 Write 内短缺，物理回采根因未验证。L-37 证据工具定向 7/7、V6 Host 209/209。Preflight `CHANGES_REQUIRED`，仍计 `0/2–3`；正式 20 轮未开始，M0 `CHANGES_REQUIRED`，AP `SKIPPED_BY_USER / NOT_VERIFIED`。见 [S-25 设备报告](V6_M1_AEC_DIAGNOSTIC_DEVICE_REPORT.md)。下步在服务侧分别复现答偏和分段停顿。

## 2026-11-08 L-36 S-24 AEC diagnostic candidate evidence (DOCS_COMPLETE / BUILD_REVIEW_PASS)

Docs-only evidence record is in [L-36 report](V6_M1_AEC_DIAGNOSTIC_REPORT.md). Candidate `claw4-learning-v6-m1-aec-diag-s24-20261108-01`, source `5a9dbfcf66ad6d8c505a8d3be8126e8362d1fb03`, manifest SHA-256 `8c082e7199e81561d93d648e17abe6e0f9d76aa0043282bddb3e51b5d7f45fbe`; build `BUILT_NOT_FLASHED`, independent R-18 `PASS`. Device validation `NOT_VERIFIED`; no Flash authorization is implied. Bootloader output differs from S15 and is excluded from any permitted write payload. L-34 remains `PREFLIGHT_CHANGES_REQUIRED / TTS_RECAPTURE_OBSERVED`, full Preflight `0/2–3`, formal 20 `NOT_STARTED`; M0 `CHANGES_REQUIRED`; AP `SKIPPED_BY_USER / NOT_VERIFIED`. Diagnostic counters do not establish acoustic delay, AFE feed, AEC effectiveness, or near-end performance.

## 2026-11-08 L-34 S-17 Voice Preflight 05

Single 427.176 s continuous capture with explicit USB reset (not cold boot); no build, Flash, or app readback. ELF prefix `33bcb2d01`, target model and NAS OTA/WS observed. NAS remains L-33 prewarm image/config/container, restart 0, HTTP 403/traceback 0. Three exercise scenarios were observed but none qualifies as a complete round: R1 operator reported a complete audible answer and ~1 s wait, NAS ASR→first-audio marker 1411.991 ms, no extra ASR; exact R1 prompt not established. R2 controlled near-end marker was reported once with no other operator speech; ASR/LLM/audible response confirmed, plus two ASR→LLM forwards matching normalized substrings of preceding TTS during/at the playback boundary. Strong recapture/self-reply observation in this interruption exercise; physical root cause and general AEC/near-end remain `NOT_VERIFIED`. R3 idle→next Wake in the same capture had a normal count and no reported self-response; no extra ASR through capture end. A delayed scheduled silence-end prompt matched its known NAS hash and was natural idle, not ASR. Parser Wake count 0 reflects its literal-only allowlist; private safe timeline recognizes staged Wake string forms, AFE detected total 2; no parser/product change. Crash 0, I2S read failures 0, heap/PSRAM unknown, no measured true speaker onset. Current Preflight `PREFLIGHT_CHANGES_REQUIRED / TTS_RECAPTURE_OBSERVED`, credited full rounds `0/2–3`; formal 20 `NOT_STARTED`; M0 `CHANGES_REQUIRED`; AP `SKIPPED_BY_USER / NOT_VERIFIED`. No speculative fix or new retest requested. S-23 read-only audit: AFE Wake/audio processor/device AEC enabled; speaking keeps Voice processing while listening. TX reference is post-volume after I2S write returns; RX consumes bounded FIFO, underflow may feed zeros, delay 0 uncalibrated. Prior 0/90 ms comparison did not prove benefit. Root cause unproven. Any future diagnostic should first collect aligned aggregate TX acceptance/reference-active/underflow/queue occupancy, mic/reference envelopes and AEC state, then playback-only vs one near-end contrast on the same candidate; no blind gain/delay, server muting/uplink gating, or implied Flash authorization. Evidence and limitations: [L-34 report](V6_M1_VOICE_PREFLIGHT05_REPORT.md); safe summary SHA-256 `923f90097c92398d19059778d29ba7413c78e834f448d0ff46c7a50c6283ae76`.

## 2026-11-08 L-33 Ollama prewarm service evidence

A-07 bounded internal connection-scoped preload candidate `claw4-nas-prewarm-20261106-01`: source `d587f415e29fc3385eebd1858efce8847a5cba60`, S-22 fix `f95ce4679e8842cf21b68353ed81a99e2e8b0dd0`; R-16 `PASS`, targeted Host `9/9`, integrated V6 Host `199/199`. Image built 2026-11-06. Isolated synthetic WS text-to-server-audio `2/2`; first case model absent before connect and at hello (7 ms), observed resident before question (8472 ms from connect); question-to-first-Opus `2173/1513 ms`. Root rollout completed 2026-11-08 Asia/Shanghai: active image `sha256:97c36ec5638a97d47756e906e0c449926ebf4192e701c6bece0ce7912c99d1c1`, container `6f7389a8a62b3215b48404753fc66278712b1e4c7a2f8778109f47f08b38cc20`, restart 0, config `e56859eb205c6124c66cc30275d643556c9666e66ec2ceaa1ae4f4f55f344911` unchanged. Local HTTP 200/expected WS. Active synthetic WS `2/2`, expected answer/TTS stop, 0 HTTP 403/decode errors; question-to-first-Opus `1932/1835 ms`. Compose delta image/build only; old image retained as rollback target, no rollback. First owner guard attempt stopped before mutation due to NAS Python 3.10 lacking `hashlib.file_digest`; the evidence script was corrected to streaming hash before successful retry with the same reviewed image/tests. No helper INFO marker was visible; no helper-load-duration or confirmed resident-branch-log claim. This is synthetic service-path evidence, not controlled cold/warm end-to-end A/B, device turn, ASR, or playback validation. L-25 is historical for its prior runtime; L-27 prior device evidence does not transfer. M0 `CHANGES_REQUIRED`; AP `SKIPPED_BY_USER / NOT_VERIFIED`; Preflight `0/2–3`; formal 20 `NOT_STARTED`; M1 not accepted; no M1.5/UI work. Full provenance and artifact SHA-256 values: [L-33 report](V6_M1_OLLAMA_PREWARM_REPORT.md).


## 2026-11-06 L-32 NAS synthetic stage profile（组件证据，不是设备轮次）

Root 对实际 Ollama provider 与 EdgeTTS stream/Opus decode wrappers 以固定合成输入完成三次隔离串行组件试验：LLM first yield `6798.94/209.69/185.12 ms`，LLM complete `6969.56/380.74/354.53 ms`，TTS first MP3 chunk `1266.23/1201.92/1622.91 ms`，TTS request `1652.47/2586.35/2157.92 ms`，first Opus frame `1856.11/2683.83/2257.40 ms`；三次均匹配预期合成关系，均解码 33 frames/31,680 samples，decode error 0。它串行等待完整 LLM 后再跑 TTS，不是 live device turn、跨服务耗时或 streaming overlap 测量，也不是受控冷/热模型对比；模型试验前已 resident，未强制 unload 或改 keep-alive。另一次模型自然过期后的 native 合成请求显示 `resident=false`，耗时 5577 ms（load 4962.079 ms、prompt evaluation 425.016 ms、generation 186.803 ms）；仅证明该请求由模型加载主导，不解释 S-17 的 8.325 秒 marker interval 或设备时延。在 L-32 service snapshot 中 NAS image/config/container identity 与 restart 0 未变化；这不是当前服务身份。在 L-32 service snapshot 中，R-15 对集成 `8892ae63cbfdf096088f3f7b9b59a304bc71c565` 独立 `PASS`；当时完整 V6 integration Host suite `190/190, 0 fail/error/skip`，NAS identity 当时未变化。后续当前服务见 L-33。详见 [L-32 stage profile report](V6_M1_STAGE_PROFILE_REPORT.md)。这份组件证据不补足真实轮次 ASR/LLM/TTS/device first-audio、heap/PSRAM、AEC/near-end 或绑定 next Wake 指标；L-27 正面可听响应保留，Preflight 仍 `0/2–3`，正式 20 轮未开始，M0 `CHANGES_REQUIRED`，AP recovery `SKIPPED_BY_USER / NOT_VERIFIED`。S-22 的 A-07 实现经 R-16 `PASS`，Root 完成 NAS synthetic service rollout；当前范围与限制见 L-33。

## 2026-11-06 L-27 S-17 Voice Preflight 04（当前设备证据）

300 秒连续采集，配置上限正常结束；显式 USB reset（非 cold boot），无构建或 Flash。单一有效启动 ELF anchor 匹配 `33bcb2d01`，目标模型、NAS OTA/WS 均观察到。用户确认立即 Wake 并听到正确的受控答案；normalized ASR marker 匹配受控问题，expected-answer TTS marker 观察到。ASR→TTS marker 间隔 8.325 秒，不等于扬声器实音延迟。该窗口观察到一次 ASR、无额外 ASR；不构成 AEC PASS。后段 NAS `LLM_INPUT` hash 与配置结束提示精确匹配，符合 120 秒 silence timeout 的 scheduled close/farewell 路径，不是第二个 ASR。用户另报告在采集边界第二次立即 Wake，但 UART 未绑定第二个 Wake：记 `USER_REPORTED_NEXT_WAKE / UART_NOT_VERIFIED_CAPTURE_BOUNDARY`，保留正面用户报告，不判成功绑定或失败。286 个输入窗口、RMS max 2615、I2S errors 0、crash 0；heap/PSRAM unknown。完整 gate 仍保守计 `0/2–3`（AEC、near-end、完整 next-Wake binding 未闭合），正式 20 轮未开始。M0 `CHANGES_REQUIRED`，AP outage/recovery `SKIPPED_BY_USER / NOT_VERIFIED`。详见 [L-27 Preflight 04 报告](V6_M1_VOICE_PREFLIGHT04_REPORT.md)。L-25 NAS synthetic service verification 是其旧 runtime 的有效历史证据；当前 service 状态见 L-33，且仍与设备证据分账。

## 2026-11-06 L-25 NAS ASR/prompt repair（NAS 服务证据；设备状态已由 L-27 更新）

L-25 source `150fe555a83105ad10852865ec363404f24d9a78`（S-20 `f436a8f` + L-24 `b58e958`）普通 push 并核对远端 SHA；S-20 定向 Host `10/10`、完整 V6 Host `175/175`。R-13 对 L-24 README rollback-guard 修复复审 `PASS`（source `ce19ee77f037c2973c5c835779d2926f81e1a34d`）。L-26 路由修复普通 `extra_hosts` 合并首次被 root guard fail-closed 拒绝，未改 live config/service；随后 Compose `!override` retry 经 R-14 `PASS`（集成 source `426f187c4ec9c916c09e4edebfbdea919ccce7b8`）。生产与回退 overlay 均解析为唯一 NAS host 映射。Root sole-owner 部署无重建、无刷机：image `9cd9…`、config `e568…`、container `5af9aa…`、restart 0、未执行 rollback；manifest exact-byte SHA256 `0b61eca72f33ab98d482dafc1d1f337c0a5a0bf908baf4e0219e1c9007ce7d16`。post-deployment source/Ollama/prompt/model identity checks 与 OTA HTTP 200 / 预期 WS endpoint 通过。两个独立 synthetic WebSocket text cases 均匹配预期答案并收到 TTS stop；binary 4,377/4,622 B，解码 31,680/32,640 samples @16 kHz，decode errors 0，first audio 8,494/2,086 ms，总时长 10,543/4,190 ms。仅 `NAS_SERVICE_VERIFIED` synthetic service path：WS text probe bypasses ASR producer；prompt/cache检查在新 Python process，不是 live server memory。**L-25 服务快照时的设备状态**（后续实测见 L-27）：Preflight `0/2–3`，正式 20 轮未开始，AEC/near-end/next Wake `NOT_VERIFIED`；无设备测试、Flash 或 rebuild。M0 `CHANGES_REQUIRED`，AP outage/recovery `SKIPPED_BY_USER / NOT_VERIFIED`。见 [L-25 报告](V6_M1_ASR_PROMPT_REPAIR_REPORT.md)。

## 2026-10-20 L-23 S-17 Preflight 03（历史快照；后续服务与设备状态见 L-25/L-27）

> **SUPERSEDED current status:** L-23 remains historical device evidence. Current NAS service evidence is L-25; current device observations are L-27.

> **SUPERSEDED 历史快照（2026-09-23）**：Candidate19 已构建但未刷机；Candidate17 DEVICE 观察仅属于 Candidate17。Candidate19 没有 DEVICE PASS。旧工具测试统计按发生时间分别为 C19 构建时 68 项、接管基线 83 项（增加 15 项）；均为 Host 工具测试，不是设备验收。AEC NOT PASS；旧 `clipped=0` 计数无效。

## 2026-10-20 L-23 S-17 Preflight 03（历史快照；后续服务与设备状态见 L-25/L-27）

> **SUPERSEDED current status:** L-23 remains historical device evidence. Current NAS service evidence is L-25; current device observations are L-27.

L-20 provider 修复后的 `preflight-03` 使用同一 S-17 app/model 与已核验 L-20 NAS image/config；未刷写设备。438.889 秒 UART capture 按 stop file 正常结束、无 serial error，COM7 已释放。用户确认 Wake 并听到包含“1/2”的回答，主观延迟约 5 秒，但正确性不明；ASR 286,062 ms 与 302,063 ms 在中英数字、全半角归一化后匹配受控问题，严格正则未命中是 parser 盲点，不是 ASR 错误。两组 TTS text marker 摘要 hash 相同；时间线 marker 不等于实际音频开始播放或回答正确。用户之后确认还重复提问并说过其他话，因此额外 ASR 不归因于回声。最终观测状态迁移 `speaking→listening`；没有 idle 恢复或 next Wake 证据。NAS runtime 本窗口 HTTP 403 为 0，image/config 与 restart state 未变。状态为 `WAKE_OBSERVED / AUDIBLE_RESPONSE_UNCLEAR / PREFLIGHT_CHANGES_REQUIRED`，Preflight completed `0/2–3`，正式 20 轮未开始；AEC、near-end、next Wake 仍 `NOT_VERIFIED`。NAS provider service verification 保留，但不等同 device Voice PASS。S-19 Sol 的动态 prompt→分段/清洗审计进行中；Root 的 flat system/user synthetic probe 不代表实际连接路径，当前根因未定。M0 仍 `CHANGES_REQUIRED`，AP outage/recovery 仍 `SKIPPED_BY_USER / NOT_VERIFIED`。证据见 [S-17 Preflight 03 report](V6_M1_VOICE_PREFLIGHT03_REPORT.md)。

## 2026-10-20 L-21 NAS Voice provider repair（历史服务验证；设备状态已由 L-23 更新）

L-20 source `2e9be855f3382db7f8182adfd197e94f88583e95` 已整合至 `531ac23e8ed8608179ad83d42d163c0b8f40efa5`；R-12 独立复核 `PASS`（仅 CODE/HOST/readiness）。worker Host 汇总 `165/0/0/0`、定向 `7/7`；Root NAS Docker build exit `0`。NAS 部署 image `sha256:34fb7e5daa3cf24818b459e95b0eb772063788fc52b331841e5780beed48f0cd` 正在运行，restart count 0；仅 image/build 改变，config/provider/model 保持原身份，旧 L-17 TTS fixed image `sha256:acf7314b488ad7e49232797fb42711faad637c00d29142ec782124a92b1d9291` 保留作回退目标且未执行回退。部署后 production-provider probe first-content/LLM-total `425/459 ms`，预期合成结果匹配；TTS 输出 6,480 bytes，SHA-256 `32c81da5dde3e7eff8c1878758d9e30d2f5617f07ab5ebbe524f205ba6ffb6d1`，解码 1,080 ms、RMS 3,510。此状态仅为 `NAS_VOICE_PROVIDER_SERVICE_VERIFIED / DEVICE_PREFLIGHT_PENDING`，不证明设备播放或修复 S-17 先前慢且答错的表现。该历史失败保留；修复后尚未新测真机，Preflight 0/2–3，正式 20 轮未开始。Root 已询问用户准备新测试，尚无回复，不记录为已开始。M0 仍 `CHANGES_REQUIRED`，AP outage/recovery 仍 `SKIPPED_BY_USER / NOT_VERIFIED`。证据与边界见 [L-21 NAS Voice provider report](V6_M1_NAS_VOICE_PROVIDER_REPAIR_REPORT.md)。

## 2026-10-20 L-17 NAS TTS repair follow-up（历史 service 与 S-17 Preflight 记录；当前状态由 L-21 更新）

L-17 source `812b12905cda01843f5aeb2d80835abb9bc2b084` 已由独立 R-11 复核 `PASS` 并在 NAS 部署。Root 基于同一 digest-pinned XiaoZhi v0.9.6 base 构建本地 EdgeTTS 7.3.1 image；依赖差异仅为 `edge-tts` 从 7.2.6 到 7.3.1。image ID `sha256:acf7314b488ad7e49232797fb42711faad637c00d29142ec782124a92b1d9291` 运行正常；部署后 production-provider service probe 返回 11,664 bytes、可解码 1,944 ms 音频。除 image/build 外，Compose/service config 与 NAS-local provider config 身份保持不变。原失败窗口保留历史；当前只判 `NAS_TTS_SERVICE_REPAIR=PASS`，不推断设备已播放。隔离 probe JSON 的音频 SHA 字段长度异常，未作为有效音频 hash；详见 L-18 报告。Root 未重刷 S-17 app/model，`preflight-02` 已结束：600.014 秒按上限正常停止，用户报告有响应但慢且答错，3 次 NAS interrupt、0 个新 HTTP 403；文本与状态 marker 不证明音频播放。设备状态为 `PREFLIGHT_CHANGES_REQUIRED_SLOW_INCORRECT_RESPONSE`，completed rounds `0/2–3`；正式 20 轮未开始，M1 未验收。截至本次 L-19 证据冻结，旧 Ollama native probe exit 1/result null、错误详情未保留；先前 production-provider 请求 90 秒总超时 exit 124，仅表示请求未完成，不能推断首字延迟。后续 10/20 新探针是独立证据，另行记录。NAS 相同 image 仍运行且 restart count 0。M0 仍 `CHANGES_REQUIRED`，AP outage/recovery 仍 `SKIPPED_BY_USER / NOT_VERIFIED`。详见 [L-18 NAS TTS repair evidence report](V6_M1_NAS_TTS_REPAIR_REPORT.md) 与 [S-17 device report](V6_M1_WAKE_MODEL_REPAIR_DEVICE_REPORT.md)。

## 2026-09-24 接管与用户指令状态（当前有效）

> **SUPERSEDED as the complete current NAS/provider and device status by the 2026-10-20 L-21 report:** The S-17 first-attempt Wake observation and NAS 403 warning below remain historical evidence. L-18 preserves the prior TTS repair and S-17 Preflight 02 result; current provider-service verification and pending device Preflight are recorded above. S15 results do not transfer to S17, and Candidate20 M0/AP recovery state is unchanged.

> 2026-09-27 更新：S-08 同一 Candidate 的用户辅助 Wake 尝试已连续采集并记录于 [Preflight attempt report](V6_M1_WAKE_PREFLIGHT_ATTEMPT_REPORT.md)。结论 `PREFLIGHT_BLOCKED_WAKE_NOT_OBSERVED / ROOT_CAUSE_UNRESOLVED`；不能概括为通用 WakeNet FAIL。Preflight 0/2–3，正式 20 轮未开始。

> 此前被动检查摘要仍由 [S-08 device report](V6_M1_WAKE_DIAGNOSTIC_DEVICE_REPORT.md) 保留；本次用户辅助尝试的状态与计数以 [Preflight attempt report](V6_M1_WAKE_PREFLIGHT_ATTEMPT_REPORT.md) 为准。

> **SUPERSEDED 设备状态：** 2026-09-27 S11 初始被动捕获及后续用户辅助片段仍按 [S11 AFE diagnostic device report](V6_M1_AFE_DIAGNOSTIC_DEVICE_REPORT.md) 保留；其 Candidate 与结果不转移至 S15。当前 S15 证据及 2026-10-18 只读镜像核验见 [S15 WakeNet Control 设备报告](V6_M1_WAKENET_CONTROL_DEVICE_REPORT.md)。

接管基线 `760b2aa66819f8d90186b43af4c02d9b33c8849e` 已保护至 `origin/takeover-v6-m0-c19-baseline`。Candidate20（`claw4-learning-v6-m0.20`）已构建并仅对 live `ota_0` 做 app-only 刷写；读回与 app hash 一致。候选构建布局仍与 live 分区布局不同，未执行恢复写回。A-02 结论为 `M0=CHANGES_REQUIRED`。

2026-09-24 时用户要求跳过 AP outage/recovery 刺激并直接开始下一阶段开发，随后授权在铭凡 N5 x86 NAS 部署小智服务；当时 M1 真机语音轮次尚未开始。该历史指令不改变 M0 结论、不把 AP failure/recovery 标成通过，也不代表 M1 20 轮验收已完成。后续 S11 app-only 写入及其范围见 [S11 设备报告](V6_M1_AFE_DIAGNOSTIC_DEVICE_REPORT.md)。NAS 服务已部署并通过合成连通性验证。

Candidate20 的 CODE/HOST/BUILD/DEVICE 证据分开记账；Candidate17/18/19 DEVICE 结果不得转移；旧 `clipped` 计数不用于验收。

第一实施波 L-01、L-02、S-01、S-02 均已提交并整合至 `7263f67`；L-02 定向复核修复整合至 `a128341`。独立 R-01 在 `a164f11ab5f5843d6ace5c4b990d86a29195a2fe` 复审通过，Host 结果 96/0。

| 队列 | 状态 | 说明 |
| --- | --- | --- |
| L-01 / L-02 / S-01 / S-02 | ACCEPTED | CODE/HOST 经 R-01 通过；DEVICE 证据仍按 Candidate20 单独闭合 |
| R-01 | PASS | 独立复审 source `a164f11ab5f5843d6ace5c4b990d86a29195a2fe`；Host 96/0 |
| S-03 | COMPLETE_WITH_GAPS | app-only readback PASS；设备矩阵部分观察；AP recovery 为 `SKIPPED_BY_USER / NOT_VERIFIED`；详见 [S-03 报告](V6_M0_CANDIDATE20_DEVICE_REPORT.md) |
| A-02 | CHANGES_REQUIRED | Camera 抓帧失败，AEC/唤醒、网络恢复、冷启动、稳定性、故障注入和 recovery evidence 未闭合；布局仍不匹配；见 [Gate 报告](V6_M0_CANDIDATE20_GATE.md) |
| M1-DEV-01 | ACCEPTED | Sol 定向收口；base `db97ad5994f3ee0c5e1fb4deb2fa4fa2ec3ee1ee`；提交 `75d0059a1f0ac6380c1e1e3ee5f41125a44139f2`；定向 13/13、V6 tools 109/109；仅证据工具，不代表 M1 语音验收 |
| M1-NAS-DEPLOY | SERVICE_DEPLOYED | 固定 v0.9.6 镜像、SenseVoiceSmall、本地 Ollama 和 EdgeTTS；OTA/WS/合成 LLM/TTS 连通性通过；[部署报告](V6_M1_NAS_DEPLOYMENT_REPORT.md)；DEVICE 20 轮 NOT_VERIFIED |
| L-03 | COMPLETE | Luna：根看板已同步；集成于 `bde85a5`，不改变架构或历史证据 |
| L-04 | COMPLETE | Luna：M1 Preflight/20 轮模板、日志解析与运行清单已集成至 `ee1a83b`；不改 Voice 架构或既有证据契约 |
| S-04 | COMPLETE | Sol：两处 NVS 初始化已失效关闭；新 Candidate `claw4-learning-v6-m1-preflight-s04-r02-20260925-02` 的 BUILD/Host/身份已冻结至 `f5343c2`；旧 app/ELF `SUPERSEDED` |
| R-02 | PASS | 独立 Sol reviewer：新 stage/镜像/锁哈希匹配，构建来源与集成代码 21/21 Git blob 相等；Host 120/120，设备仍 `NOT_VERIFIED`；仅放行 S-05 的 2～3 轮 Preflight |
| S-05 | BLOCKED_ENDPOINT_MISMATCH | 设备身份/live 布局与 app-only 写入及独立读回通过；启动后实际访问外部 `api.tenclass.net` HTTPS/MQTT，而非 NAS 7443/7444，语音轮次 0；用户已断电、硬件 owner 已释放；见 [设备报告](V6_M1_VOICE_PREFLIGHT_DEVICE_REPORT.md)。修正端点后须新 Candidate/复审/重核身份；AP outage/recovery 不重派 |
| S-04-ENDPOINT | COMPLETE | 原 Sol owner：M1 staged source 固定 NAS OTA/WS 端点，忽略旧 NVS OTA URL、拒绝外部 MQTT/WS 与自动升级；新 Candidate `claw4-learning-v6-m1-preflight-endpoint-s04-r03-20260925-03` 已冻结，旧 Candidate 作废 |
| R-03 | PASS | 独立 Sol reviewer：Host 123/123、22/22 源码映射、13/13 staged 输入、7/7 产物及锁/缓存哈希匹配；仅放行新 Candidate app-only 启动/端点核验，现场只访问 NAS 7443/7444 后才可做 2～3 轮 Voice Preflight |
| S-05-RETRY | BLOCKED_WS_ENDPOINT_NOT_VERIFIED | 新 Candidate app-only/独立读回 PASS，NAS OTA 7443 现场连接；两段 Wake 探针捕获之间有 53 秒空档，用户语句无法绑定，WS 7444 和 Wake 均不得判 PASS/FAIL，完整 Voice 0 轮；用户已断电。见 [重试报告](V6_M1_VOICE_PREFLIGHT_RETRY_DEVICE_REPORT.md) |
| S-05-WS-VERIFY | BLOCKED_WS_ENDPOINT_NOT_VERIFIED | 同一 Candidate 未重建/重刷；连续 326 秒捕获覆盖用户一次唤醒词尝试及回复，但未见 Wake/WS/外连/崩溃标记；不能判一般性 Wake FAIL，WS 7444 仍 NOT_VERIFIED，完整 Voice 0 轮；见 [连续捕获报告](V6_M1_VOICE_PREFLIGHT_WS_VERIFY_REPORT.md)。用户已确认设备断电，COM7 已释放 |
| S-06-WAKE-DIAG | DIAG_COMPLETE / ROOT_CAUSE_UNRESOLVED | 只读检查 324 条参考队列状态均为 idle/零计数，M1 未编译输入 RMS/读取失败诊断；未读出语音内容。不能定位该次未唤醒原因；详见 [诊断报告](V6_M1_WAKE_DIAGNOSTIC_REPORT.md)。设备保持断电，未操作硬件 |
| S-08-WAKE-DIAG-CANDIDATE-EVIDENCE | DEVICE_DIAGNOSTIC_COMPLETE / WAKE_AND_WS_NOT_VERIFIED | R-05 `PASS` 于 manifest revision `36d6443`；merged source `70d463938526ba768f889ebd548f8afd8a03f3af`。同一 S-08 Candidate app-only write/readback PASS，启动于 `ota_0`，观察到 NAS OTA HTTP `192.168.3.100:7443`，未观察外部 Tenclass；WS 7444 与 M1 Wake marker 未观察。48 个输入诊断窗口、771840 mic samples、RMS max 536、peak max 6080、读失败 0、crash markers 0；heap/PSRAM unknown。无 speech，Preflight 0 轮，正式 20 轮未开始。详见[设备报告](V6_M1_WAKE_DIAGNOSTIC_DEVICE_REPORT.md)；不得继承旧 Candidate Voice 结果 |
| S-08-PREFLIGHT-ATTEMPT | PREFLIGHT_BLOCKED_WAKE_NOT_OBSERVED / ROOT_CAUSE_UNRESOLVED | 同一 S-08 Candidate；只读 app 身份核验成功后，进行一次 201.328 秒连续 UART 捕获。188 个输入窗口 / 3,023,200 mic samples，RMS max 2,507、peak max 21,979、I2S read failures 0；观察到 NAS OTA 7443 一次，未观察到 Wake、WS 7444、外部端点或 crash marker。两次用户报告均无法绑定到准确声学帧；第一轮问题语句 `NOT_VERIFIED`。Preflight 0/2–3，正式 20 轮未开始。见 [尝试报告](V6_M1_WAKE_PREFLIGHT_ATTEMPT_REPORT.md)；根因未确定 |
| L-08-M1-CONTINUOUS-CAPTURE | HOST_COMPLETE / DEVICE_CAPTURE_USED | Luna high；`c4600aa` + 定向修复 `d5326fa`。有界连续 UART 采集、时间/字节索引和无载荷状态文件；定向 9/9、V6 Host 138/138。首次 COM7 冒烟检查因串口未枚举而未启动；之后同一工具成功完成 201 秒连续采集并用于 S-08 Preflight 取证。此采集仍不代表 Voice PASS |
| L-09-S08-PREFLIGHT-EVIDENCE | DOCS_COMPLETE | 同一 S-08 Candidate 的用户辅助尝试报告与两级看板更新；捕获/用户报告的证据边界、私有哈希均已记录。仅文档整理，不作根因判定或 WakeNet FAIL 推断 |
| L-11-M1-AFE-DEVICE-EVIDENCE | DOCS_COMPLETE | S11 Candidate 的 app-only/readback、分区不变和初始被动 AFE 输入诊断已记录；用户讲话未确认，不判 WakeNet FAIL/PASS、不计 Preflight。后续捕获由 L-12 同步。见 [设备报告](V6_M1_AFE_DIAGNOSTIC_DEVICE_REPORT.md) |
| L-12-M1-VOICE-OBSERVATION-SYNC | DOCS_COMPLETE | 同步 S11 后续用户辅助捕获：`voice-probe-02` 与 `post-restart-01` 各观察到 Wake/WS 与状态活动，其他捕获有用户报告无响应；不精确绑定话语与日志、不判一般性 WakeNet PASS/FAIL、不计完整 Preflight。S14 opt-in 诊断补丁 R-08 `PASS`（Host diagnostics only），未构建、未设备验证，不构成 S14 Wake PASS；见 [设备报告](V6_M1_AFE_DIAGNOSTIC_DEVICE_REPORT.md) |
| L-14-S15-EVIDENCE-RESUME | DOCS_COMPLETE | 补录 S15 Candidate 历史 app-only 写入/readback 与分区不变摘要、R-09 构建复核状态、9/27 诊断及 10/18 app 身份核验/被动启动摘要；另记录运行加载模型与候选目标模型不一致。`voice-rearm-02` 串口异常中断，用户确认一次 Wake 尝试但未观察到即时响应；捕获不构成完整 Preflight 或 WakeNet 通用 FAIL/PASS。模型修复授权待定。见 [S15 设备报告](V6_M1_WAKENET_CONTROL_DEVICE_REPORT.md) |
| S-15-M1-WAKENET-CONTROL-CANDIDATE | R-09 BUILD_REVIEW_PASS / MODEL_MISMATCH_CONFIRMED | S15 app-only 写入/readback 与分区不变；当前 app 身份核验匹配，但 live model catalog/runtime load 为 `wn9l_hai1tai4ling2`，S15 构建目标为 `wn9_nihaoxiaozhi_tts`。模型修复授权待定；不做目标词验收，不将被动/中断捕获记为 Voice round。Preflight 仍 0/2–3。见 [Candidate 报告](V6_M1_WAKENET_CONTROL_CANDIDATE_REPORT.md) 与 [设备报告](V6_M1_WAKENET_CONTROL_DEVICE_REPORT.md) |
| L-15-SRMODEL-READONLY-VERIFIER | HOST_ACCEPTED | `c4bb339`；只读模型目录、权重哈希与前缀校验；定向 10/10、集成 V6 Host 158/158。真实 live dump 正确返回目标模型缺失；不构成 DEVICE PASS |
| S-17 / R-10 | MODEL_REPAIR_VERIFIED / WAKE_OBSERVED / VOICE_BLOCKED_NAS_TTS_403 | Bundle `claw4-learning-v6-m1-model-repair-s17-20261018-01` 复用 S15 app、不重建；R-10 `PASS`，用户授权的单地址模型写入、prefix/full readback、边界与正确模型启动均核验通过。首个同步尝试用户确认 Wake 并提问但未听到答案；NAS EdgeTTS 403 warning 后续由 L-17 处理。Preflight 已完成 0 轮。见 [修复方案与回执](V6_M1_WAKE_MODEL_REPAIR_PLAN.md) 及 [设备报告](V6_M1_WAKE_MODEL_REPAIR_DEVICE_REPORT.md) |
| L-16-S17-DEVICE-EVIDENCE | DEVICE_EVIDENCE_RECORDED / WAKE_OBSERVED / VOICE_BLOCKED_NAS_TTS_403 | 记录授权写入/读回/边界核验、目标模型启动及 395.281 秒捕获。用户报告 Wake 成功并提问，但无可听答案；NAS 检查见 EdgeTTS 403 warnings，后续修复归 L-17。不是完整 Preflight round；完成轮数仍 0。见 [S-17 设备报告](V6_M1_WAKE_MODEL_REPAIR_DEVICE_REPORT.md) |
| L-17-NAS-EDGE-TTS-FIX / R-11 | NAS_IMAGE_DEPLOYED / REVIEW_PASS | L-17 source `812b12905cda01843f5aeb2d80835abb9bc2b084`；R-11 `PASS`；同一 pinned base，仅 EdgeTTS 7.2.6→7.3.1；NAS image 与 provider probes 详见 [L-18 report](V6_M1_NAS_TTS_REPAIR_REPORT.md)。不判 DEVICE playback |
| L-18-NAS-TTS-EVIDENCE | DOCS_COMPLETE / NAS_TTS_SERVICE_REPAIR_PASS / PREFLIGHT_CHANGES_REQUIRED_SLOW_INCORRECT_RESPONSE (historical device result) | 汇总旧 NAS TTS build/rollout 与 provider probe，并记录 S-17 `preflight-02` 慢且答错的历史观察；L-19 冻结时旧 latency probes 无有效结果，后续 L-20/L-21 另有 provider 修复与探针。本行不覆盖当前 `DEVICE_PREFLIGHT_PENDING`。见 [报告](V6_M1_NAS_TTS_REPAIR_REPORT.md) 与 [S-17 device report](V6_M1_WAKE_MODEL_REPAIR_DEVICE_REPORT.md) |
| L-20 / R-12 | SOURCE_INTEGRATED / REVIEW_PASS | L-20 source `2e9be855f3382db7f8182adfd197e94f88583e95`，集成 base `531ac23e8ed8608179ad83d42d163c0b8f40efa5`；R-12 `PASS` 仅限 CODE/HOST/readiness；Host `165/0/0/0`，定向 `7/7`。实际 NAS build 与 rollout 由 Root 独立执行，不等于设备验证 |
| L-21-NAS-VOICE-PROVIDER-EVIDENCE | DOCS_COMPLETE / NAS_VOICE_PROVIDER_SERVICE_VERIFIED | 文档记录 build、rollout、HTTP/WS/service 与 provider synthetic probes；config/model 身份不变，仅 image/build 改变。其设备 pending 状态已由 L-23 更新。见 [报告](V6_M1_NAS_VOICE_PROVIDER_REPAIR_REPORT.md) |
| L-23-S17-PREFLIGHT03-EVIDENCE | DOCS_COMPLETE / WAKE_OBSERVED / AUDIBLE_RESPONSE_UNCLEAR / PREFLIGHT_CHANGES_REQUIRED (historical device evidence) | 记录 438.889 秒同步 UART、用户确认 Wake 与可听响应但答题正确性未确认；strict regex parser 缺陷与 normalized ASR 匹配已区分。额外 ASR 不归因于 echo；正式 20 轮未开始，AEC/near-end/next Wake NOT_VERIFIED。L-27 是更新的设备观察。见 [报告](V6_M1_VOICE_PREFLIGHT03_REPORT.md) |
| L-25-NAS-ASR-PROMPT-REPAIR | DOCS_COMPLETE / NAS_SERVICE_VERIFIED | S-20 + L-24 integrated source `150fe555a83105ad10852865ec363404f24d9a78`; Host focused `10/10`, V6 full `175/175`; R-13 `PASS` after README fix, L-26 `!override` route correction R-14 `PASS` at `426f187c4ec9c916c09e4edebfbdea919ccce7b8`. Root NAS rollout reused image `9cd9…`, config `e568…`, no build/Flash, restart 0. Manifest SHA `0b61eca72f33ab98d482dafc1d1f337c0a5a0bf908baf4e0219e1c9007ce7d16`; active synthetic WS 2/2 expected-answer/TTS-stop cases, decode errors 0. WS probes bypass ASR producer and do not prove DEVICE. See [report](V6_M1_ASR_PROMPT_REPAIR_REPORT.md) |
| L-27-S17-PREFLIGHT04-EVIDENCE | DEVICE_EVIDENCE_RECORDED / AUDIBLE_CONTROLLED_ANSWER_OBSERVED / FULL_PREFLIGHT_GATE_INCOMPLETE | 300-sec capture; correct audible controlled answer confirmed, expected-answer marker, normalized ASR marker match; ASR→TTS marker 8.325 sec, not speaker playback latency. One ASR / no extra ASR in window (not AEC PASS); same-window 120-sec silence timeout end-prompt explains late transition. User-reported next Wake at capture boundary is not UART-bound. Full-gate credit `0/2–3`, formal 20 unstarted; AEC/near-end/next-Wake binding remain NOT_VERIFIED. See [report](V6_M1_VOICE_PREFLIGHT04_REPORT.md) |
| L-32-NAS-STAGE-PROFILE | COMPONENT_PROBE_RECORDED / HOST_REVIEW_PASS | Three isolated fixed synthetic component trials over actual Ollama/EdgeTTS wrappers; timing table and safe artifact hashes in [report](V6_M1_STAGE_PROFILE_REPORT.md). Not live pipeline/device timing; does not change L-27 Preflight `0/2–3`, formal 20 unstarted or M1 acceptance state |
| S-22-NAS-MODEL-WARMUP | HOST_REVIEW_PASS / NAS_SERVICE_VERIFIED | A-07 candidate reviewed R-16 PASS; targeted 9/9, integrated 199/199; isolated synthetic WS 2/2; Root rollout active synthetic WS 2/2. Full evidence and limits in [L-33 report](V6_M1_OLLAMA_PREWARM_REPORT.md). No DEVICE/ASR/M1 acceptance claim.

Candidate20 已有有限 DEVICE 日志、会话和 readback 事实，但不满足同候选 M0 完整证据；旧全片备份的分区表不同于当前设备，不能作为当前布局的已验证恢复基线。M0 Gate 保持 `CHANGES_REQUIRED`。M1 主机工具与 NAS 部署/合成连通性已完成；M1 验收仍定义为同一候选、同一服务版本下 NAS 连续语音 20 轮和方案规定的故障测试。旧 relay 学习闭环及 Candidate05–08 的 READY 入口均为 `SUPERSEDED`，不构成当前授权。

以下未再次标注的旧看板内容均为历史快照（SUPERSEDED），其中遗留的“当前有效”、READY 或派发入口只保留历史证据，不构成现行队列。

| 顺序 | 工作 | 负责人 | 状态 | 放行与证据 |
| --- | --- | --- | --- | --- |
| 0 | 架构/迁移构建入口/边界检查 | Codex | REVIEW_READY | 代码/文档已交付；78 case PASS，协调器受应用控制阻断，不能标全量 PASS |
| M0-1 | 四方源码冻结 + 环境/恢复清单 | Codex | IN_PROGRESS | SHA/IDF6.1/依赖锁已冻结；32MiB 完整备份和实际布局已核对，恢复写回尚未实测 |
| M0-2 | Claw4 Board Port | Codex | IN_PROGRESS | SD 挂载、metadata-only camera sensor init、触摸与电源键短/长按识别已实机确认；Candidate18 的限时单帧 RAW8 诊断已构建，尚未刷机验证。硬件矩阵解析已覆盖 SD 单次挂载、电源键短/长按和相机单帧/清理结果（接管基线共 83 项 Host 工具测试；C19 构建时为 68 项，之后新增 15 项；不代表新增实机验证）。电源键产品动作未实现。物理 RX ch1 保持静默；诊断版软件参考可进入 AFE ch1，但 AEC 效果未通过 |
| M0-NET | 隐藏网络回退与可复现依赖补丁 | Codex | REVIEW_READY | f47afda；62工具测试、7生产方法Host场景、IDF构建通过；真机未验证 |
| M0-NET-ERR | 网络失败恢复增量 | Codex | REVIEW_READY | 候选10编译链接通过，正常隐藏网络回退及取IP实测；同步调用失败分支未故障注入 |
| M0-3 | Candidate13 回归与音频闭环 | Codex | IN_PROGRESS | Candidate14/15 证实软件参考注入至 AFE ch1；90ms 与 0ms 两组各两次播放结果不一致，且非配对测试，AEC NOT PASS。Candidate17 五分钟静置采样无复位，读取失败/参考丢帧为 0；旧 clipped 字段不具削波证据，Candidate19 的 near_full_scale_n 已构建、未刷机。交互/AEC/播放期 WakeNet 仍待复测。Candidate18 单帧相机取帧等待实机验证；还需设备网络同步失败注入与完整长稳 |
| M1 | NAS 连续语音 20 轮 | Astra/Sol/Luna 按任务拆分 | WAKE_AND_CORRECT_AUDIBLE_RESPONSE_OBSERVED / FULL_PREFLIGHT_GATE_INCOMPLETE; completed=0/2–3 | L-25 NAS service verification is historical for its prior runtime; current synthetic service verification is L-33. L-27 `preflight-04` observed a correct audible controlled answer and matching normalized ASR/TTS markers; 8.325 sec is marker interval, not speaker playback latency. A late scheduled end-prompt transition was classified from the 120-sec silence path. User reported a second immediate Wake at capture boundary, but UART did not bind it. Full-gate credit remains 0/2–3; formal 20 rounds unstarted; AEC and near-end NOT_VERIFIED. M1 not accepted; M0 remains `CHANGES_REQUIRED`, AP recovery `SKIPPED_BY_USER / NOT_VERIFIED`. `preflight-02` slow/incorrect result remains historical. See [L-27 report](V6_M1_VOICE_PREFLIGHT04_REPORT.md), [L-25 NAS report](V6_M1_ASR_PROMPT_REPAIR_REPORT.md), and [S-17 device report](V6_M1_WAKE_MODEL_REPAIR_DEVICE_REPORT.md) |
| M1.5 | 七命令 pre-LLM router | Codex | BACKLOG | M1；认证/幂等/结果确认契约 |
| M2 | 真实学习闭环 | Codex；可拆 WorkBuddy 辅助 | BACKLOG | M1.5；在线/离线/重启/补传 |
| M2.5 | 离线主动提醒 MVP | Codex | BACKLOG | M2；RTC/TimeAuthority、缓存/内置音频恢复 |
| P0 总验收 | V6 原方案 §10 十一步 | Codex | BACKLOG | 20 轮 + 命令 + 断 NAS 提醒 + 完成 + PWA |
| M3 | Camera/WrongBook 业务 | 待分配 | HOLD | P0 总验收通过 |
| M4 | Learning Memory | 待分配 | HOLD | M3；事实与对话记忆独立 |

历史辅助任务建议（SUPERSEDED，不构成当前授权）：冻结 Board 接口后补硬件矩阵记录模板与重跑脚本；冻结 NAS schema 后补合成集成用例。尚未 READY，不能自行修改 Board/Voice 架构或沿 V5.3 继续接线。实际下发时另给允许路径、Base SHA、独立分支、测试、停止条件，Codex 按不可变提交复核。
