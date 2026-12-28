# M2-LA-10 隔离家庭、离线练习和自动操作

2026-12-28（NAS 时钟）。Claw4 b94d038，加速器 a6acf48。测试网关使用 21bf485 的 backend/app，本轮没有改动其源码。

## CODE

家庭模式只在 RAM 中保留最近成功读取的一张闪卡或一道题。有效期 10 分钟，从在线取得内容时起算。用户在同一科目遇到网络读取失败时，可以翻卡或选择答案。顶部显示“离线 · 联网核对”。核对时先 GET，匹配学生、年级、学期、日期、版本、科目、题目 ID、正文与选项顺序，才恢复草稿。学生再次确认才会 POST。更换档案、撤权、过期或不可信日期清除缓存。提交结果不明确时禁止离线替代核对。错题、打卡和学习币不离线写入。断电不保留草稿，尚无多题下载或持久补交队列。

![LVGL 合成题目断网练习截图](M2_LA_10_OFFLINE.png)

## HOST

- [跨仓脚本](../../tools/v6/test_family_wire.ps1)验证 C++ 客户端、临时 Next.js 和代理。后端 89 项通过，1 条已有 Starlette 弃用警告。V6 主机回归 279 项通过。启动环境见[动态名单](M2_LA_10_STUDENTS.md)。
- 新增断网测试覆盖保留答案、恢复先读后确认、跨日、版本变化、选项换序、过期、换科、撤权、回执不明和重复断网。
- LVGL 720×720 主机夹具模拟 13 个动作、8 次读、0 次写。原 10,000 轮界面回归通过，141 个控件，测试文本缺字 0，LVGL 峰值 68,320 B。使用 Zig 0.14.1 目标 x86-windows-gnu 与已有的 32 位 LVGL 静态库。重建夹具时给 run_accelerator_lvgl_fixture.py 增加 `--family-smoke`。

## NAS

仅在原 LA-10 验证目录的 family-21bf485 子目录部署。通过 git archive 取加速器 src、package.json、package-lock.json、next.config.mjs、postcss.config.mjs、tailwind.config.ts 和 tsconfig.json，以及 Claw4 backend/app。复核锁文件与 learning4 一致，复用 NAS 的 Node 24.22.3 与 learning/node_modules 构建。独立加速器只监听 127.0.0.1:3107。测试脚本每次新建临时家庭和授权，复用原测试身份进行挑战鉴权。与旧脚本共用控制锁，不可同时运行。

从已配置 SSH 别名的本机 PowerShell 复跑。默认只在 NAS 回环 8745 做自动验证，完成后退出。第二条 SSH 命令仅在需要真机联调时运行，独占 8744 最多 1800 秒，前台等待，到时关闭。不要和旧的 nas-learning.sh start 同时启动。脚本退出后执行最后一条命令复查。

```powershell
$base = '/vol2/1008/docker/claw4-learning-validation-20261114/la10-ac87cd6'
$run = "cd $base/family-21bf485 && ../../venv/bin/python -B managed_nas_validation.py"
ssh claw4-codex $run
# 可选的五分钟设备窗口
ssh claw4-codex "$run --device-seconds 300"
ssh claw4-codex "cd $base && bash nas-learning.sh status && ss -ltnH 'sport = :3107 or sport = :8745'"
```

实测九、七、八、七年级四档案。TLS、原设备挑战、名单顺序和归属检查通过。七年级评分、八年级故意答错、错题复习、数学待审均成功，三次重复写入均被拒绝，另两人进度不变。缩权 403、无默认回退、撤权 401 通过。设备窗口 150 秒，四个档案均无版本变化。结束后原监听 0/5，3107 和 8745 无监听，临时档案 0，常驻服务仍在运行。Windows curl 使用 Schannel 时返回吊销状态未知，Python 使用验证 CA 和主机校验访问 8744 健康检查返回 200。

## BUILD

在原 m1 暂存中更新对应源码与摘要，使用 ESP-IDF 6.1。两个应用均只适合 ota_0，ota_1 容量不足。以下为已配置 ESP-IDF 环境中的编译步骤，不包含刷机。先将诊断镜像和 ELF 单独归档，再运行普通构建，避免生成目录留下诊断应用。

```powershell
$stage = 'G:\CLAW4\v6\la09'
python tools/v6/family_smoke_plan.py --source $stage
ninja -C "$stage/build" -f family-smoke.ninja -j3
# 核验并归档诊断版 xiaozhi.bin 和 xiaozhi.elf 后再继续
ninja -C "$stage/build" -j3
```

- [普通版](M2_LA_10_OFFLINE_BUILD.json) 7,777,776 B，ota_0 余 1,659,408 B。镜像和 ELF 均无 FAMILY_SMOKE 标记。
- [诊断版](M2_LA_10_DIAGNOSTIC_BUILD.json) 7,779,392 B。只有 learning_preview.cc、accelerator_lvgl_view.cc 启用 CLAW4_FAMILY_SMOKE。只匹配指定四个合成档案，自动进入学习、切换、翻卡、选答案、回切与退出，不按提交键。观察串口 FAMILY_SMOKE_START、STEP、PASS 或 STOP。程序使用 LVGL 点击事件，不能据此确认实体触控精度。图像取自主机夹具，尚未实现真机截屏。
- 本机两套文件保存在 G:\CLAW4\la08\out\la\private\offline-candidates，分别为 standard 和 diagnostic。已核对两套 SHA-256 和诊断标记。未上传镜像或原始串口记录。

## DEVICE

原配对、已安装的启动预载版，未重置、未刷机。COM3 只读 122.032 秒，4 次 ACCEL_DONE 均为 200。未见学习点击、栈保护或回溯。原始日志 SHA-256 为 8ad5d969dc7e99e9bb8a521950c099dd424d89a4c5faf9d48c3e97ce0a92b1e6。

后续经授权后才能刷入诊断版，在隔离窗口观察 13 步返回结果及学习进度是否保持不变。动态名单、断网恢复、真实屏幕和交互仍待真机验收。正式身份网关和真实档案均未接入。
