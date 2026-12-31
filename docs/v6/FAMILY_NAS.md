# 异机联调与家庭 NAS · 2026-12-28

## 2026-12-31 · 正式拍照服务

已获授权部署。保留现场新增教材、外网验证、原设备认证、两名学生授权和原来的 NAS 常驻机制。网关只增加设备照片 POST，应用从现场源码副本应用 deploy/claw4-photo 适配。运行镜像 ID 为 02b0ccd056267dab7b76b1366161b7ed4a10d25ba582d3323b3b65578955fa99。不要用旧版开发分支覆盖现场。

更新前在独立卷备份应用、证书、网关、SQLite、学生存储与旧镜像，校验 SHA-256、数据库及档案结构。切换前追加快照，切换后与原档案逐字节一致。回滚优先只还原应用、网关代码和旧镜像，保留新学习进度、照片和当前授权。完整备份及凭据仅留在 NAS 受限目录。

未认证、越权和过期请求分别返回 401、403、409。两名学生的今日、闪卡、刷题和错题接口正常。真机上传后收到 201，网页图片接口返回 200，照片可解码。待整理照片已纳入原定时备份，并通过手动快照核对。网页切到对应学生，刷新后打开错题本中的 Claw4 待整理，核对后再保存。无自动外发识别。

两个项目的常驻容器为 claw4-xiaozhi-v6（7443、7444）和 learning-accelerator-app-1（旧网页 53188、HTTPS 53189）。原有学习语音服务和配对文件保持原样。原短时联调环境默认停机。8744 已切换至正式家庭网关，旧长测服务已暂停。不要启动旧脚本争用此端口。

## 家庭设备直连 · 2026-12-29

设备使用新 CA 和单独的挑战凭据。NAS 家庭网关只允许设备接口，持有家长授权的设备令牌，通过 53189 的 HTTPS 设备 API 读取和提交。首次授权时以加速器当前学生为默认，之后设备可独立切换。测试配对及队列保留在旧命名空间，不导入体验成绩。家长端可在「Claw4 设备」撤权。临时登记入口已关闭。

NAS 的 claw4-family-live 目录由用户级 cron 每分钟调用 watch.sh。enabled 控制拉起，停机前要先暂停拉起并核对 pid 的命令行。不要用测试脚本控制正式网关。该网关复用旧目录内的 Python venv，清理旧测试目录前需迁移依赖。加速器更新需保留本地设备认证规则，核对证书有效期。检查时不要打印凭据、学生信息或完整响应。

~~~powershell
$live='/vol2/1008/docker/claw4-family-live'
ssh claw4-codex "cd $live && test -f enabled && curl -fsS --cacert ca.pem https://192.168.3.100:8744/health && tail -5 live.log"
~~~

构建时在原有 M1 学习预览参数上指定正式公有 CA、8744 HTTPS 地址和 --family-pairing-sha256。与测试配对选项互斥。用 verify_accelerator_build.py 核对 CA、镜像和实机分区表。正式配对只向匹配 ELF 与帧摘要的 USB 设备发送一次。不得把设备私密帧、令牌或 PIN 放入 Git。

## 历史长期体验实例（已暂停） · 2026-12-29

用户授权持续运行的独立测试服务使用 8a2e12f 固件和 4f28528 月历接口。保持唯一的局域网设备入口 8744，独立加速器监听回环 3107，沿用原测试配对。此实例绑定独立体验身份。测试进度留在 NAS 隔离目录，不与正式档案持续同步，不连接 53189。未经另行授权不要关闭、重建、覆盖体验档案，或并行启动旧版测试脚本。

测试服务位于以下目录。使用原有 NAS 别名只读查看状态。

~~~powershell
$slot='/vol2/1008/docker/claw4-learning-validation-20261114/la10-ac87cd6/family-21bf485'
ssh claw4-codex "cd $slot && tail -3 long-8a2e12f/service.log && ss -ltnH 'sport = :3107 or sport = :8744'"
~~~

NAS 用户级 cron 每分钟运行一次 long-8a2e12f/ensure.sh。仅在 enabled 存在且监管进程不在时启动，服务沿用 family-control.lock。long_8a2e12f.py 验证独立数据目录后启动两个子进程，检查 TLS、挑战鉴权、名单和两份体验档案的今日、题目、闪卡和错题读取。2026-12-29 00:35 主动终止测试监管进程，00:36 自动恢复，健康检查 200，重启前后档案摘要相同。未做整台 NAS 重启测试。

经用户授权结束长测时将 long-8a2e12f/enabled 改名为 disabled，等候监管循环退出，复核两个端口均关闭。恢复时改回 enabled，等待下一次 cron 检查。不要删除数据、凭据或替换配对文件。所有本地配置和原始日志仅留在隔离区。

证书维护须早于北京时间 2027-01-12 17:44，设备信任的测试 CA 于次日 19:53 到期。轮换 CA 前核对固件内嵌的信任链，安排重新编译和单独授权刷机，禁止关闭证书验证。

## 动态名单隔离窗口

[家庭授权、短时离线与诊断步骤](M2_LA_10_OFFLINE.md)使用独立的临时合成家庭，支持同年级学生。下文旧的固定年级入口仍可用于历史回归。两个环境共用测试设备端口，一次只开一个。

## 其他主机接手

从两仓库 main 新建工作分支，记录 SHA。复核 Claw4 包含 82d81142、学习加速器包含 7cae568。阅读 [迭代报告](M2_LA_08_09.md) 和 [设备协议](https://github.com/revercgy-hub/learning-accelerator/blob/main/docs/Claw4设备接口.md)。先运行主机测试，再启动 NAS 测试服务。在已授权的同一家庭局域网主机上准备 SSH 客户端和该主机自己的授权密钥，核实 NAS 主机指纹。示例使用 SSH 默认身份。

```sh
ssh codex@192.168.3.100 'bash /vol2/1008/docker/claw4-learning-validation-20261114/la10-ac87cd6/nas-learning.sh status'
ssh codex@192.168.3.100 'bash /vol2/1008/docker/claw4-learning-validation-20261114/la10-ac87cd6/nas-learning.sh start'
```

看到 Validation ready 后，用原配对真机打开学习页。依次核对九、七、八年级测试学生，完成闪卡评分、答题、错题翻面、打卡待审和设备重新进入。检查学生隔离、回执连续性、网络恢复后不重复计分、切页稳定性和闹钟抢占。保留脱敏记录，按 CODE / HOST / BUILD / DEVICE 分开报告。不要记录令牌、身份文件或真实学生信息。未另行授权不得刷机、重新配对或接触真实档案。

退出设备学习页，确认没有其他人在联调后执行以下命令。脚本检测连接与进程归属，忙时等候重试。

```sh
ssh codex@192.168.3.100 'bash /vol2/1008/docker/claw4-learning-validation-20261114/la10-ac87cd6/nas-learning.sh stop'
```

[控制脚本](../../tools/v6/nas-learning.sh) 安装在已有的 LA-10 部署目录，复用该目录的 start.sh 和 stop.sh。脚本只控制临时测试服务，三个合成档案分别在回环 3104、3105、3106，内部后端 8743，设备 HTTPS 入口 8744。新开发主机无需复制 NAS 数据目录。当前 8744 证书于 **北京时间 2027-01-12 17:44** 到期，验证 CA 于次日 19:53 到期。到期前需安排 CA 和叶证书更新并核对设备信任链，禁止跳过 TLS 验证。换开发主机不改变设备信任链。

## 家庭代理接入边界

- 8744 的 app.lan_validation 只供合成档案。严禁将其切到正式家庭数据。开发后端含测试家长身份，不能直接开放为生产网关。
- 家庭代理代码使用既有设备挑战鉴权与实时 child 绑定。CLAW4_ACCELERATOR_CHILD_ID 是代理所绑定的家庭身份。CLAW4_ACCELERATOR_STUDENTS 可显式列出该身份允许使用的加速器学生 ID，以逗号分隔，首项为默认。它和加速器端家长授权取交集。未设置时只用加速器默认学生，拒绝 students 与显式选择。不得同时启用合成名单。代理的 BASE_URL、TOKEN 和 CA_FILE 均采用 CLAW4_ACCELERATOR_ 前缀，只在受保护的服务端配置。
- 家庭身份映射已在本机临时环境验证。[动态名单固件](M2_LA_10_STUDENTS.md)已编译，待部署验收。固件从 GET students 获取名单，选择后 GET 和 POST 均带 student，POST 的 JSON 也须一致。切换时清除预取、旧回执和未提交选择。403 清除本地选择，409 刷新后让用户重新确认。不要改用 demo 参数访问正式学生。

## M2-LA-10 家庭授权复跑（2026-12-28，按 NAS 时钟）

**CODE** 从 Claw4 `096895f` 与 [学习加速器 `a6acf48`](https://github.com/revercgy-hub/learning-accelerator/commit/a6acf48b8e056499041631ff0eae928b31bad348) 开始。新增 [test_managed_family_roundtrip](../../backend/tests/test_accelerator_proxy.py)。使用测试数据库、FastAPI TestClient 和回环地址上实际运行的 Next.js，临时生成家长 PIN、设备凭据和三个合成档案。临时实例退出后清理数据。不要指向正式实例或提供正式凭据。

在 Claw4 仓库根目录运行，使用安装好后端测试依赖的 Python，以及 Node.js 24.22.3。示例假定加速器工作树在同级 accelerator10。未设置测试路径时仅跳过此跨仓用例。

```powershell
$env:CLAW4_TEST_ACCELERATOR_REPO = (Resolve-Path ../accelerator10).Path
Push-Location $env:CLAW4_TEST_ACCELERATOR_REPO
try {
    npm.cmd ci --prefer-offline --no-audit --no-fund
    if ($LASTEXITCODE) { throw 'npm ci failed' }
    npm.cmd run build
    if ($LASTEXITCODE) { throw 'Next build failed' }
    node scripts/verify-claw4.mjs
    if ($LASTEXITCODE) { throw 'accelerator checks failed' }
} finally { Pop-Location }
python -m pytest -q backend/tests
python -m unittest discover -s tools/v6 -p 'test_*.py'
```

**HOST** 后端 89 通过（含跨仓用例，1 条 Starlette 弃用警告），V6 279 通过。加速器独立验证通过，包括家长 PIN、并发提交、重启撤权与备份恢复、15 张卡、20 道题和 80 币。

| 本机跨仓场景 | 已验证结果 |
|---|---|
| 家长授权 3 人，代理允许 2 人 | 仅显示交集，按代理默认学生访问，越界和 demo 均返回 403 |
| 切到第二人评分、故意答错、查看错题正反面、数学打卡 | 回执版本递增，错题仅本学生可见，待审未加币，第一人今日记录不变 |
| 请求与正文学生不一致、重复提交 | 返回 409，重新读取与成功回执一致 |
| 家长收窄到第一人 | 第二人读写均为 403，默认学生为空，不自动转写第一人 |
| 轮换、撤销凭据 | 旧凭据 401，新凭据可读，撤销后 401 |

**NAS 接口** 既有 8744 合成代理经 TLS 和挑战鉴权，按九、七、八、九顺序读取 today、cards、questions，12 次均为 200，学期为 9-1、7-1、8-1、9-1。未认证 401，越界 demo=6 返回 403，设备入口 /api/store 返回 404。家庭授权用例仅运行在本机，未部署到 NAS。

**BUILD** 加速器 Next.js 构建通过。沿用现有设备固件，未重新构建 ESP32-P4、刷机或改变配对。

**DEVICE 待验收** COM3 只读 420 秒（08:21–08:28），92,530 字节。LEARNING_ENTRY、ACCEL_DONE、RINGER active、Guru Meditation、Stack protection 与 Backtrace 均为 0。九、七、八年级合成档案版本前后分别为 3、37、4，当日评分、答题、获得币和待审均无变化。未取得屏幕操作反馈，不能据此确认真机切换、提交、长稳或闹钟抢占。下次按本文上方步骤，在操作者就位后启动测试窗口，优先完成切换、提交、退出再进和回切核对。

**收尾** NAS 测试监听数 0/5 → 5/5 → 0/5，控制脚本确认保留配对数据。两个常驻容器运行中。未上传串口原文或任何凭据，未使用正式学生档案。
