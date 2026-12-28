# Claw4 设备首页与学习打卡

下载或检出整个 [ui 目录](ui)，打开 [index.html](ui/index.html) 可离线切换 14 个画面。点击学习打卡、学生名、闪卡、刷题或每日打卡可跳转到相关样例。各画面的合成进度相互独立，预览不会访问设备或提交数据。

| [设备首页](ui/00_device.png) | [学习打卡](ui/01_family.png) |
| --- | --- |
| ![四入口](ui/00_device.png) | ![今日学习](ui/01_family.png) |
| [翻面评分](ui/03_flashcard_flipped.png) | [答题解析](ui/05_question_explained.png) |
| ![闪卡](ui/03_flashcard_flipped.png) | ![解析](ui/05_question_explained.png) |
| [每日打卡](ui/06_checkin_overview.png) | [数学任务](ui/07_checkin_math_dialog.png) |
| ![任务](ui/06_checkin_overview.png) | ![确认](ui/07_checkin_math_dialog.png) |

## 月历、时钟与点选反馈

| [日间屏保](ui/09_clock_day.png) | [夜间屏保](ui/10_clock_night.png) |
| --- | --- |
| ![日间](ui/09_clock_day.png) | ![夜间](ui/10_clock_night.png) |

首页空闲两分钟，时钟可信、未计时、未响铃且未进行语音或设置操作时显示屏保。北京时间 06:00 至 17:59 显示日间主题，轻点返回。首页右上角和屏保显示 BQ27220 电压估算电量，参照 Metalio 的 3.3 至 4.2 V 范围，读取失败显示 --%。不改动关机策略。主机图片的时间和电量为示例。

点击今日学习进入[本月打卡](ui/08_month.png)。[加速器改动](https://github.com/revercgy-hub/learning-accelerator/commit/4f285283d0caabbc22b2e847aebf33005645dde0)复用网页打卡日历，将当月每天的 done 标志按日期顺序编码为 monthDays。橙色边框表示今天。旧接口没有该字段时显示月记录暂不可用。

点选题目时先提供按压颜色，选中后局部更新选项和提交按钮。串口 QUIZ_UI 仅记录动作类别、排队及处理微秒数，ACCEL_REQUEST 记录操作类别及请求毫秒数。计时不包含手指按下至释放、面板扫描和最终显示时间。不要据此断定触摸硬件时延。

新版本主机验证包括 V6 的 279 项、加速器 C++ 单测、跨仓后端 89 项、LVGL 13 步合成操作与 10,000 轮界面测试。夹具 199 个控件，测试文本缺字 0，覆盖点击月历、返回和屏保唤醒。Next.js 构建与 [ESP32-P4 构建](M2_LA_10_CLOCK_BUILD.json)通过。

### 真机与后续优化

2026-12-28 经授权，将 7aa87d4 对应的 7,808,416 字节应用写入 ota_0，原应用备份匹配 3ce56d8。完整读回与 CLOCK_BUILD 一致，复位前七段保护区校验不变。启动识别 ELF 前缀 d3e361a15 与原配对。启动早期有两条 esp-tls 日志，随后今日同步成功。设备实际电量显示、屏保唤醒与月历实屏效果需现场确认。

19:21:52 采样时，串口累计 31 个学习请求返回 200。10 次选项点击的应用排队加处理时间中位约 150 ms，8 次提交请求中位 564 ms，最长 1082 ms，8 次均返回预载。当前程序在处理选项时可能先等 50 ms 的 LVGL 锁，未取得时还会走一般刷新路径再等 100 ms。耗时与等待上限接近，尚未独立测量锁竞争或触控到屏幕出图的全程时间。

[后续候选](M2_LA_10_FAST_BUILD.json)在已有 LVGL 锁的点击回调里更新选项样式和提交键，应用队列仍负责校验和提交，拒绝时恢复会话状态。主机夹具在不执行整页渲染的情况下依次验证四个选项颜色与提交状态。10,000 轮和 279 项 V6 回归通过。该候选未刷入，不能用上述旧测量声称已提速。

## CODE

设备首页使用四个 324 × 208 按钮。study_art.h 以 LVGL 图元绘制机器人、番茄钟和设置图标，图案不接收点击。设备状态和对话内容在主机上用示例代替。家庭模式点姓名切换档案，今日获得和可用余额分开显示。断网保留联网核对。闪卡用淡紫色，刷题用杏色，解析按字高分配剩余空间，长内容保留滚动。每日打卡显示各项审核状态，周末试卷单独记录。

## HOST

Windows 使用 Zig 0.14.1、暂存组件和 20/30 像素中文字库。V6 主机回归 279 项通过。720 × 720 夹具复用已编译的 LVGL 主机库，156 个控件，样例缺字数 0，合成家庭流程 13 步、8 读、0 写。新断言覆盖切换页返回按钮和示例解析页无需滚动。已检查 11 张 PNG 的尺寸及预览页面索引。

在已配置主机编译器的环境中可用仓库脚本复跑。$cc 和 $cxx 指向匹配的主机 C 和 C++ 编译器，$stage 指向已暂存本次源码的工程。

~~~powershell
python -m unittest discover -s tools/v6 -p 'test_*.py'
python tools/v6/run_accelerator_lvgl_fixture.py --lvgl "$stage/managed_components/lvgl__lvgl" --fonts "$stage/managed_components/78__xiaozhi-fonts" --cc $cc --cxx $cxx --family-smoke
~~~

## BUILD

ESP-IDF 6.1，使用普通版工程 G:/CLAW4/v6/la09 更新板级覆盖文件与清单后执行 `ninja -C "$stage/build" -j3`。[构建核验](M2_LA_10_DESIGN_BUILD.json)通过。应用 7,792,800 B，ota_0 余 1,644,384 B，ota_1 放不下。应用和 ELF 未发现 FAMILY_SMOKE_START。

## DEVICE

2026-12-28 经用户授权，将 3ce56d8 普通版写入 COM3 对应的 ESP32-P4。先备份原应用，SHA-256 与[诊断版](M2_LA_10_DIAGNOSTIC_BUILD.json)一致。仅写 ota_0（0x200000），完整读回 7,792,800 字节，与[普通版](M2_LA_10_DESIGN_BUILD.json)逐字节一致。复位前对比引导区、分区表、出厂 NVS、运行 NVS、OTA 数据、PHY/模型区、ota_1 共七段校验值，均未改变。

复位后 70 秒串口记录到一次从 ota_0 启动，ELF 前缀 62c38d1cb，识别原配对。两次 ACCEL_DONE 成功，未见诊断流程启动、崩溃或额外启动。没有上传镜像、档案、设备标识或原始串口日志。

仍待实屏确认字体、触摸区域、切换学生与年级、翻卡、答题解析和返回路径。上一版诊断结果不能代替本版交互验收。
