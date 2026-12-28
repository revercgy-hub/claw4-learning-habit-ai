# M2-LA-10 家庭学生选择与提交核对

## CODE

Claw4 e9b5293，配合学习加速器 a6acf48。家庭代理仅在配置了学生范围时给成功的 today 响应加上 familyRoster。初次读取使用代理默认学生。设备从 GET students 获取家长授权与代理名单的交集，按学生 ID 选择，之后每个学习请求显式携带 student。已有合成入口继续使用 demoGrade，不能与家庭名单混用。

![主机 LVGL 720×720 合成档案选择界面](M2_LA_10_STUDENTS.png)

每页三人，当前实现支持七至九年级、最多 32 人。示例特意安排两名七年级学生。切换时丢弃旧题、选择、预载和回执，保留请求序号以拒绝迟到响应。选择只保存在内存中。403 清除档案，刷新后只读名单，不把操作改投默认学生。409 不自动重放。提交回执丢失时先核对原学生进度，核对成功前禁止重复提交或切换。

## HOST

- Zig 0.14.1 主机编译 C++17 客户端与会话测试通过。临时 SQLite 和回环 Next.js 验证代理授权、缩权和撤权。后端 89 项通过，1 条已有 Starlette 弃用警告。
- 测试通过标准输入把 12 份合成响应交给固件 C++ 客户端回放，覆盖名单、两名学生的今日进度、闪卡、答题、错题和打卡。模拟评分成功后会话丢失回执，首次核对断网，再次核对成功。客户端只发一次评分，恢复后的版本和学习币与服务端一致。测试没有通过 USB 或无线网络驱动实体设备。
- V6 主机 279 项通过。原 w64devkit 的 as.exe 不可用，使用隔离目录中的 Zig，摄像头测试夹具支持 Clang 格式检查与独立输出目录（55c1870）。
- 720×720 LVGL 主机夹具检查学生分页和选择，随后执行原有 10,000 轮回归。139 个控件，测试文本缺字 0，LVGL 峰值 65,676 B。截图使用合成数据，不代表设备实拍。

本机 PowerShell 复跑使用现有后端虚拟环境和已构建加速器。若缺少 Next.js 构建，先按 [FAMILY_NAS](FAMILY_NAS.md) 安装锁定依赖并构建。脚本不启动 NAS。

```powershell
Set-Location G:\CLAW4\la10
$env:Path = "G:\CLAW4\toolchains\node-v24.22.3-win-x64;$env:Path"
$env:PYTHONUTF8 = '1'
& ./tools/v6/test_family_wire.ps1 -Accelerator ../accelerator10 -Python ../la08/backend/.venv/Scripts/python.exe -Zig ../la08/out/host-zig/ziglang/zig.exe
$env:CLAW4_S02_CXX = (Resolve-Path ../la08/out/host-zig/zig-cxx.cmd).Path
$env:CLAW4_S02_OUT = Join-Path $env:TEMP ("claw4-host-" + [Guid]::NewGuid())
python -m unittest discover -s tools/v6 -p 'test_*.py'
```

## BUILD

ESP-IDF 6.1，ESP32-P4，复用已核验的 m1 暂存与验证 CA。构建目录 G:\CLAW4\v6\la09\build，应用 xiaozhi.bin。[镜像摘要](M2_LA_10_STUDENTS_BUILD.json)记录 7,778,176 B，ota_0 可用余量 1,659,008 B，ota_1 不适配。校验了 19 个编译单元和 23 个 Wi-Fi 文件。分区校验沿用上次读回的表。

## DEVICE

本轮未刷机，原设备仍是启动预载修复版。NAS 测试监听 0/5。已有 8744 实例提供固定合成档案，单独刷入新固件不会启用动态名单。下一步需在隔离环境将一个临时家庭的多名合成学生通过新版代理授权给测试设备，核对切换、撤权、丢失回执和重进。保留正式档案、配对与 NVS 不变。未实现持久离线补交，未部署正式身份网关。
