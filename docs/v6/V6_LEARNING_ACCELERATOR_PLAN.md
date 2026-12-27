# V6 学习终端接入学习加速器（v1 在线协议）——已有模块清单、差异表与适配方案

## 当前入口

两仓库从 `main` 拉取。当前家庭代理与设备验证步骤见 [异机联调](FAMILY_NAS.md)。参见 [接手指令](START_HERE.md) 和 [V6 看板](V6_TASK_BOARD.md)。以下设计正文保留开发时的分支与历史快照。

关联需求：[Issue #1 `[V6 学习终端] 接入学习加速器：按教材章节同步闪卡、刷题与每日打卡（AI 开发交接）`](https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1)
原始设计基线：`codex/v6-windows-local @ d6b7e92dbb8f419a79b54a2ea24228ed03d048a9`
原始联调快照：`learning-accelerator`（分支 `codex/claw4-learning-integration @ ba981479735f3f83d4c408078781c055d45f665a`）
当前阶段范围：**Host 协议适配、家庭后端代理适配、C++17 状态机与文本/公式格式化、合成 Fixture 与主机回归、720×720 LVGL 页面接入与渲染验证、测试档案隔离联调。**
硬件门禁：**未经另行授权不刷机、不改分区或配对数据、不部署 NAS、不操作真实学生档案。**

---

## 一、已有可复用模块清单

| 模块路径 | 当前职责 | 本次复用与保留策略 |
| --- | --- | --- |
| `firmware/main/sync/http_transport.h` & `single_flight_http_transport.{h,cpp}` | 平台无关阻塞 HTTP 接口与单飞（single-flight）互斥传输层，确保网络与 JSON 解析不在 LVGL 主循环执行 | **直接复用**：学习加速器客户端基于 `HttpTransport` 实现，由后台 Worker 单线程串行请求 |
| `firmware/main/sync/backend_client.{h,cpp}` & `wire_codec.{h,cpp}` | 既有设备挑战认证（`POST /api/v1/devices/challenge` → `POST /api/v1/devices/auth`）、今日专注任务（`GET /api/v1/children/{child_id}/tasks/today`）与事件队列（`POST /api/v1/events/batch`） | **原样保留并复用设备挑战认证**：不破坏或混用既有今日专注任务与离线事件 Outbox，新增独立的 `accelerator_codec` 与 `accelerator_client` |
| `integration/v6/board/claw4-learning-v6/learning_today.{h,cc}` & `backend_http_time.h` | 独立 FreeRTOS 后台网络任务（`TodayTransport`）、专用 LAN CA 校验、HTTPS `/health` 时间锚定（`Claw4TimerPreviewAcceptBackendTime`）、退避重试 | **保留并复用同一 HTTPS 传输与设备鉴权通道**：在既有 `claw4_today` 后台 worker 中按需投递学习加速器异步请求，不阻塞触摸、语音、闹钟与计时 |
| `integration/v6/board/claw4-learning-v6/preview_pages.{h,cc}` & `timer_preview.{h,cc}` | 720×720 顶层遮罩面板互斥管理（`Home / Timer / Learning`），闹钟响铃时临时接管为 `Timer` 页、停铃后自动恢复原页面 | **直接复用**：学习加速器视图嵌入既有 `PreviewPage::Learning` 入口，闹钟弹出期间冻结学习提交，停铃返回后恢复原闪卡/题目/打卡状态且不重复提交 |
| `integration/v6/board/claw4-learning-v6/learning_preview.{h,cc}` & `learning_voice_mcp.{h,cc}` | 既有学习入口页面、专注倒计时、NVS Outbox 持久化与小智 7 条学习语音指令 MCP 绑定 | **保留既有专注任务能力**：在学习面板顶部提供「练习打卡（学习加速器）」与「专注任务」模式切换（保留原有专注计时、事件队列与语音回执能力，不另建冲突任务系统） |
| `integration/v6/board/claw4-learning-v6/ui_fonts.{h,cc}` | 720×720 中文字体（`font_noto_sans_common_20_4.bin`）与 Material Symbols 图标辅助函数 | **直接复用**：结合可移植公式/粗体文本转换器，核验屏上可显示字符与不可渲染公式拦截 |
| `backend/app/main.py` & `security.py` & `store.py` | 家庭后端：维护设备注册、挑战签名认证、设备与 `child_id` 绑定关系 | **扩展家庭后端适配路由**：保留设备既有挑战认证 Bearer Token，在家庭后端提供 `/api/v1/children/{child_id}/accelerator/*` 转发适配层，将设备绑定身份映射至学习加速器的固定 `CLAW4_TOKEN` / `CLAW4_CHILD_ID`（同时客户端亦支持受审配置下的 Bearer 直连模式） |

---

## 二、既有学习服务与学习加速器 v1 接口差异表

| 维度 | Claw4 既有学习服务（V6 M1.5/M2） | 学习加速器在线接口 v1 | 适配处理原则 |
| --- | --- | --- | --- |
| **身份与鉴权** | 设备持 `device_id` + `device_secret` 经 `challenge/auth` 换取短期设备 JWT（含绑定 `child_ids`） | 服务端以环境变量 `CLAW4_TOKEN` + `CLAW4_CHILD_ID` 固定绑定单学生，`Authorization: Bearer <token>`；禁止真机使用 `/api/claw4-simulator/` 或 `X-Claw4-Simulator` | **默认走家庭后端适配**：设备仍使用既有挑战认证访问家庭后端 `/api/v1/children/{child_id}/accelerator/...`，家庭后端校验设备与 `child_id` 绑定后，以服务端持有的 `CLAW4_TOKEN` 访问学习加速器 `/api/device/...`。客户端同时抽象端点策略以支持测试/受审直连，且硬编码拒绝任何 `/api/claw4-simulator` 路径与模拟头 |
| **接口路径** | `GET /api/v1/children/{id}/tasks/today`<br>`POST /api/v1/events/batch` | `GET /api/device/today`<br>`GET /api/device/cards[?subject=...]`<br>`GET /api/device/questions[?subject=...]`<br>`POST /api/device/cards/review`<br>`POST /api/device/answers`<br>`POST /api/device/checkin` | 严格隔离两套路径与数据结构；**禁止**将新接口伪装为原有 `tasks/today` 或放入 `NvsOutboxStorage` 事件 ACK 队列重放 |
| **数据权威与职责** | 设备本地 `DomainReducer` 维护任务状态与专注计时，生成带序号事件异步补传 | **学习加速器全权负责**出题、判题、FSRS 复习间隔调度、错题入库、离线打卡待审记录与金币结算；设备仅负责展示与在线提交 | 设备侧使用纯在线视图状态机 `AcceleratorSession`，不自行推算教材映射、不本地发币、不伪造离线成功 |
| **并发与版本控制** | `(device_id, event_id, sequence)` 幂等与连续序号 ACK | 乐观并发控制：每次 `GET` 返回 `{student, revision, today}`；每次 `POST` 原样带回**读取该条目时**的 `{student, revision, today}` | `AcceleratorSession` 为当前展示的闪卡/题目独立冻结其条目快照凭证 `(student, revision, today)`；后台摘要刷新不覆盖未提交条目的凭证；提交超时/丢回包后进入「结果待核对，请刷新进度」状态，绝不自动换新 `revision` 重发 |
| **错误语义** | `401/403` Auth pause，`409` sequence gap/conflict，`422` invalid event | `401` 未绑定/令牌失效，`409` 档案版本/学生/跨日冲突，`422` 内容超出当前教学范围、无效或已提交（JSON 含 `{"error":"..."}`） | 精确映射为 `AuthError (401/403)`、`ConflictError (409)`、`RejectedError (422)`、`NetworkUncertain`（POST 传输中断/超时待刷新核对），在 UI 明确提示并引导刷新 |
| **文本与公式展示** | 短任务标题（纯文本 ≤160 字节） | 含中英文、换行、`**粗体**`、`*斜体*` 及 LaTeX 行内/块级数学公式（`$...$`、`$$...$$`），ID 允许中文不透明字符串 | 实现可移植 ` FormatAcceleratorText`：清理 Markdown 粗体/标题标记，将常见初中数学公式（分数、正负号、乘除、幂次、根号、不等号、希腊字母、绝对值等）转为 UTF-8 可读数学文本；若检测到复杂嵌套/矩阵/未知 LaTeX 命令无法可靠转写，标记 `formula_unsupported=true` 并提示「含复杂公式，请在网页端查看或换一题」，绝不把残缺公式当作完整题目误导作答 |
| **离线边界** | 本地 Outbox 持久化，断网可开始/完成专注并在恢复后批量补传 | **v1 仅支持在线读写**，无幂等事件 ID、无离线批量补传与跨日记账接口 | 断网时不写入本地持久队列、不显示虚假成功；保留当前页面并明确提示「连接中断，结果待刷新核对」 |

---

## 三、分层架构与模块设计

### 1. 可移植 C++17 协议与交互状态机（`firmware/main/accelerator/`）
遵守 `tools/v6/baseline.py` 边界规则（零 LVGL / ESP-IDF / FreeRTOS / mbedtls 头文件依赖，编译开启 `-Wall -Wextra -Werror`）：
- `accelerator_types.h`：定义 `SummarySnapshot`、`CourseLocation`、`SubjectOption`、`FlashcardView`、`QuestionView`、`AnswerResult`、`OfflineTaskSpec`、`OfflineTaskStatus`、`Item Lease (student, revision, today)` 与错误分类 `AcceleratorErrorKind`。
- `accelerator_codec.{h,cpp}`：
  - 解析公共摘要（兼容 `taskCount=5` 新规则与 `taskCount=2` 旧记录，校验 `student`、`semesterKey`、`today`、`revision`、`counts`、`goals`、`offline`、`availableCoins`、`earned`、`checkedToday`、`streak`、`completedCoreCount`）。
  - 解析 `GET cards`（可选 `card` + `subjects`，四档 `intervals`）与 `GET questions`（可选 `question` + `subjects`，强制 `2..4` 个选项，提交前无答案）。
  - 编码三条 `POST` 请求体（`cards/review`、`answers`、`checkin`，严格校验 `math` 必带 `mode in {normal, hard}`、语文/英语不带 `mode`），解析返回的新摘要、`result`（`correct/answer/explanation`）及 `{"error":"..."}` 错误正文。
  - 安全保护：拒绝超长响应（>32 KiB）、深度超限 JSON、缺失必填字段、越界选项索引；日志与诊断摘要绝不输出令牌、真实姓名或题干内容。
- `accelerator_text.{h,cpp}`：
  - 处理中英文、`\r\n` 换行归一化、`**粗体**` / `*斜体*` / `###` / `>` 标记剥离。
  - 安全转换初中常见 LaTeX 数学表达（如 `$-2$`、`$\frac{a}{b}$`、`$x^2$`、`$\sqrt{3}$`、`$\pm$`、`$\times$`、`$\div$`、`$\le$`、`$\ge$`、`$\neq$`、`$\pi$`、`$\triangle ABC$`、`$\angle A$`、`$|-5|$` 等），并对无法无损表示为纯文本字形的复杂 LaTeX 标记 `has_unsupported_formula = true`，供题目/闪卡渲染层安全拦截。
- `accelerator_client.{h,cpp}`：
  - 基于 `sync::HttpTransport`，支持**家庭后端代理路径**（`/api/v1/children/{child_id}/accelerator/...` + 设备挑战认证 Token）与**直连路径**（`/api/device/...` + Bearer Token）。
  - 硬门禁校验：拒绝任何包含 `claw4-simulator` 或 `/api/store` 的 URL，绝不发送 `X-Claw4-Simulator` 请求头。
- `accelerator_session.{h,cpp}`：
  - 面向 720×720 触摸屏的纯状态机（首页 `Today` / 闪卡 `Cards` / 刷题 `Questions` / 每日打卡 `Checkin`）。
  - **防连点与单飞请求序号（`request_seq`）**：同一时刻最多一个请求在途（`busy=true` 锁定提交按钮）；生成唯一 `request_seq`，用户返回首页或切换学科后，迟到的旧回包按序号直接丢弃，不污染当前视图。
  - **版本隔离**：每张卡/每道题保存获取该条目时的 `ItemVersion{student, revision, today}`；后台或首页刷新更新顶层摘要时，不会篡改尚未提交题卡的 `revision`；若写入返回 `NetworkUncertain`（传输超时/丢回包），锁定重提并要求先执行刷新核对（`RefreshAfterUncertainWrite`），严禁换新 `revision` 自动重发。
  - **闹钟抢占恢复**：`SetAlarmActive(true)` 时冻结交互并关闭待确认弹窗或保留当前翻面/已选选项状态，闹钟解除后原样恢复且不会触发任何重复提交。

### 2. 家庭后端代理适配层（`backend/app/accelerator_proxy.py` & `backend/app/main.py`）
- 新增配置项（默认关闭，未配置时返回 `503` / `401` 明确错误）：
  - `CLAW4_ACCELERATOR_BASE_URL`（跨设备要求 `https://`，本地回环隔离测试允许显式 `http://127.0.0.1:<port>`）
  - `CLAW4_ACCELERATOR_TOKEN`（对应学习加速器的 `CLAW4_TOKEN`，绝不写入日志）
  - `CLAW4_ACCELERATOR_CHILD_ID`（允许映射的家庭后端绑定 `child_id`，如 `child-1`）
- 新增受既有设备挑战认证保护的 6 个端点：
  - `GET /api/v1/children/{child_id}/accelerator/today`
  - `GET /api/v1/children/{child_id}/accelerator/cards`
  - `GET /api/v1/children/{child_id}/accelerator/questions`
  - `POST /api/v1/children/{child_id}/accelerator/cards/review`
  - `POST /api/v1/children/{child_id}/accelerator/answers`
  - `POST /api/v1/children/{child_id}/accelerator/checkin`
- 鉴权链：校验设备 JWT `scope == "device"` 且 `child_id` 属于该设备当前已绑定的孩子且匹配受权映射，拒绝跨孩子访问（`403`）；转发至学习加速器 `/api/device/...` 并透传 `200 / 400 / 401 / 404 / 409 / 413 / 422 / 502` 与 `{"error": ...}`。

### 3. 设备端 720×720 LVGL 页面接入与非阻塞 Worker（`integration/v6/board/claw4-learning-v6/`）
- 扩展 `learning_today.{h,cc}`：在既有 `claw4_today` 后台任务增加有界异步请求槽（`QueueAcceleratorRequest`），复用既有 `TodayTransport`（专用 LAN CA / HTTPS 校时）与 `BackendClient` 设备挑战认证，网络与 JSON 解析均在后台任务完成，完成后通过 `Application::GetInstance().Schedule(...)` 投递回应用线程。
- 扩展 `learning_preview.cc`：
  - 在既有 `PreviewPage::Learning` 面板内接入 `AcceleratorSession`，按 `720×720` 屏幕与可用区域设计原生 LVGL 视图，同时保留右上角切换回原有「专注计时任务」视图的入口，确保既有专注计时、事件补传和 7 条学习语音命令零回退。
  - 完整实现三条触摸流程：
    1. **首页与学科筛选**：展示绑定学生姓名、年级上下册（按 `grade` + `semesterKey`）、今日完成项进度（`completedCoreCount / taskCount`）、闪卡（`counts.cards / goals.cards`）与刷题（`counts.questions / goals.questions`）进度、连续打卡天数、可用金币与刷新按钮；完整覆盖加载中、空列表、断网、409 冲突、401 未绑定、服务异常提示。
    2. **记忆闪卡**：支持全部学科/单学科切换，显示服务端 `course`（学科、版本、到期复习/新卡、章节、知识点），先展示正面，点击「翻看答案」后展示背面及四档按钮（忘记了 `again` / 困难 `hard` / 记住了 `good` / 太简单 `easy` 附服务端 `intervals`），提交成功后再拉取下一张。
    3. **文字单选题**：支持 2～4 个选项、长文本滚动且底部提交按钮固定可达；选中选项后才可点击「提交答案」，提交后高亮正确项/错误项并展示服务端解析，再次点击「下一题」获取新题；若 `formula_unsupported` 则阻止盲答并允许换题或切科。
    4. **每日打卡申请**：展示闪卡与刷题达标状态，当 `taskCount > 2` 时展示语文阅读、英文时文阅读、线下数学三项线下任务状态（去打卡 / 待审核 `pending` / 已确认 `confirmed` / 重新提交 `returned`），点击后弹出二次确认（数学必选「3 道普通题 `normal`」或「1 道难题 `hard`」），无审核/发币/改目标权限。

---

## 四、分阶段实施与验证计划

1. **阶段 1（CODE + HOST 协议与客户端）**：
   - 实现 `firmware/main/accelerator/*`（`types`、`codec`、`text`、`client`、`session`）及 `backend/app/accelerator_proxy.py` + `backend/app/main.py` 路由。
   - 接入 `integration/v6/learning_core/CMakeLists.txt` 与 `tools/v6/stage_device.py`，确保 `tools/v6/baseline.py` 边界检查 100% 通过。
2. **阶段 2（HOST 合成 Fixture 与异常矩阵测试）**：
   - 新增合成 Fixture 与 C++17 单元测试 `firmware/tests/unit/accelerator/accelerator_tests.cpp`、后端代理测试 `backend/tests/test_accelerator_proxy.py`。
   - 全面覆盖：缺字段、超长文本、中文 ID 与正文、2～4 选项、空内容（无可用卡/题）、公式转写与复杂公式拦截、401 认证失败、409 并发/版本/跨日/跨学生冲突、422 越界/重复提交、迟到回包丢弃、网络超时丢回包防盲目重放、兼容 `taskCount=2`。
3. **阶段 3（HOST 720×720 设备交互与非退避验证）**：
   - 在 `integration/v6/board/claw4-learning-v6/learning_today.{h,cc}` 与 `learning_preview.cc` 接入原生 LVGL 页面与后台异步请求。
   - 编写 720×720 LVGL 像素级主机仿真与截图/性能测量夹具，驱动首页、闪卡翻面评分、单选作答解析、线下数学/阅读打卡确认、闹钟抢占恢复等完整触摸流程，输出 720×720 PNG 截图（明确标注为 Host LVGL 仿真截图，不冒充真机实拍），测量状态内存占用与交互响应耗时，并回归全部既有计时与语音测试。
4. **阶段 4（HOST 测试档案隔离联调）**：
   - 在临时隔离目录启动 `learning-accelerator`（测试档案，绝不触碰家庭真实数据）与 `claw4-learning-habit-ai` 家庭后端，驱动 C++ `AcceleratorSession` + `AcceleratorClient` 跑通全链路隔离联调：
     - 七/八/九年级、上下册、人教版与北师大版数学章节重映射（如「正数与负数」第一章 vs 第二章）、沪科版物理、七上/七下英语、整章与单知识点筛选、无映射版本（如华师大版）空状态、家长改范围后旧题卡提交 `422` 拒绝、另一测试孩子档案零改动；
     - 累计完成 15 张不同闪卡 + 20 道不同单选题获 50 币，三项线下打卡申请提交 `pending` 后模拟家长端逐项确认达 80 币且 `checkedToday=true`；
     - 验证并发/重复点击不额外增加答题次数、FSRS 复习次数或金币。
