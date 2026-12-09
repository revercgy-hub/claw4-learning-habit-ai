# V6 Windows 本地接管

2026-12-08 从 `origin/codex/takeover-v6-m0-integration` 建立 `codex/v6-windows-local`。整合源提交为 `21f202b38f0472370956db8659f5b7bc85bb6c8f`。已 fetch 核对分支历史、[V6 看板](V6_TASK_BOARD.md)和一分钟语音闹钟的源码与验收记录。本机常用开发目录及历史文档列出的 `E:\workbuddy`、`E:\v6` 均未找到现有 Claw4 工作树，因而在空的 `G:\CLAW4` 下克隆。GitHub 直连超时，clone、fetch 与上游依赖下载使用了本机已有的 `127.0.0.1:2080` 代理。

| 组件 | 本机位置与版本 |
| --- | --- |
| 开发仓库 | `G:\CLAW4\claw4-learning-habit-ai` |
| 家庭后端 | `backend\.venv`，复用 WorkBuddy 的 Python 3.13.14，依赖来自 `backend/requirements.txt`。FastAPI 0.141.1、Uvicorn 0.52.4、SQLAlchemy 2.0.52 |
| V6 主机回归 | `G:\CLAW4\toolchains\host-python` 下的 Python 3.14.7。使用 `G:\CLAW4\toolchains\w64devkit-x86-2.9.1`（GCC 16.2.0）。首次安装的 x64 工具包中 `as.exe` 后续缺失，复跑使用同版本的 x86 工具包 |
| 家长 PWA | `G:\CLAW4\toolchains\node-v24.22.3-win-x64`，Node 24.22.3 / npm 11.19.1 / Vite 6.4.3，依赖来自 `frontend/package-lock.json` |
| 固件 | `G:\CLAW4\vendor\xiaozhi-esp32`（`ac6deed`）与 `G:\CLAW4\vendor\esp-idf`（6.1 / `fff9895`）。Python 3.12.14 与 GCC 15.2.0 对应 [V6 工具链锁](../../integration/v6/idf61-environment.json)，工具和缓存位于 `G:\CLAW4\toolchains\idf61` |
| Metalio 硬件源码参考 | `G:\CLAW4\vendor\MetalioClaw4`（`ca3aa3f`）。工作树缺少 `secondary_screen/xfz1986_usb_graphic_250224_rc_sign.exe`，Git 对象仍在。V6 编译输入来自独立的 XiaoZhi、ESP-IDF 和本仓库板级覆盖层 |

## 启动和停止

在第一个 PowerShell 窗口启动家庭后端。SQLite 会自动建立合成家庭、家长和儿童数据。

```powershell
Set-Location G:\CLAW4\claw4-learning-habit-ai
New-Item -ItemType Directory -Force out/local | Out-Null
Remove-Item Env:CLAW4_BACKEND_CREDENTIAL_FILE -ErrorAction SilentlyContinue
$env:CLAW4_DATABASE_URL = 'sqlite:///G:/CLAW4/claw4-learning-habit-ai/out/local/family.sqlite3'
$env:CLAW4_TZ = 'Asia/Shanghai'
Set-Location backend
& .\.venv\Scripts\python.exe -B -X utf8 -m uvicorn app.main:app --host 127.0.0.1 --port 18743
```

在第二个窗口启动家长 PWA。Vite 的 `--strictPort` 会在端口占用时直接报错。

```powershell
Set-Location G:\CLAW4\claw4-learning-habit-ai\frontend
$node = 'G:\CLAW4\toolchains\node-v24.22.3-win-x64'
$env:Path = "$node;$env:Path"
$env:VITE_API_BASE_URL = 'http://127.0.0.1:18743'
& "$node\npm.cmd" run dev -- --host 127.0.0.1 --port 5173 --strictPort
```

打开 `http://127.0.0.1:5173`，使用项目自带的 `mock-parent-token-1` 登录。`http://127.0.0.1:18743/health` 应返回 `status=ok`。停止时在两个服务各自的窗口按 `Ctrl+C`。再次启动会保留本地 SQLite 数据。需要全新合成数据时，在启动前将 `CLAW4_DATABASE_URL` 改为 `out/local` 下另一个未使用的文件。

## 测试和依赖恢复

从新 PowerShell 窗口执行以下命令。后端 pytest 使用临时 SQLite，不读写运行服务的 `family.sqlite3`。

```powershell
Set-Location G:\CLAW4\claw4-learning-habit-ai
$hostPy = 'G:\CLAW4\toolchains\host-python\cpython-3.14.7-windows-x86_64-none\python.exe'
$env:CLAW4_S02_CXX = 'G:\CLAW4\toolchains\w64devkit-x86-2.9.1\bin\g++.exe'
& $hostPy -B -X utf8 -m unittest discover -s tools/v6 -p 'test_*.py'
& .\backend\.venv\Scripts\python.exe -B -X utf8 -m pytest -q backend/tests

$node = 'G:\CLAW4\toolchains\node-v24.22.3-win-x64'
$env:Path = "$node;$env:Path"
Set-Location frontend
& "$node\npm.cmd" test
& "$node\npm.cmd" run typecheck
$env:VITE_API_BASE_URL = 'http://127.0.0.1:18743'
& "$node\npm.cmd" run build
```

原生学习核心的 CTest 命令从仓库根目录运行。

```powershell
$sdk = 'G:\CLAW4\toolchains\idf61\tools'
$kit = 'G:\CLAW4\toolchains\w64devkit-x86-2.9.1\bin'
$env:Path = "$kit;$env:Path"
& "$sdk\cmake\4.0.3\bin\cmake.exe" -S integration/v6/learning_core -B out/v6-core-x86 -G Ninja "-DCMAKE_MAKE_PROGRAM=$sdk\ninja\1.12.1\ninja.exe" "-DCMAKE_CXX_COMPILER=$kit\g++.exe"
& "$sdk\cmake\4.0.3\bin\cmake.exe" --build out/v6-core-x86 --parallel 4
& "$sdk\cmake\4.0.3\bin\ctest.exe" --test-dir out/v6-core-x86 --output-on-failure
```

如需恢复依赖，在仓库根目录用 `uv.exe` 创建 `backend/.venv` 并同步锁定清单。前端在 `frontend` 下运行 `npm ci --no-audit --no-fund --prefer-offline`。下载超时时可给当前命令加 `--https-proxy=http://127.0.0.1:2080`。

```powershell
$uv = "$env:USERPROFILE\.local\bin\uv.exe"
$env:UV_PYTHON_INSTALL_DIR = 'G:\CLAW4\toolchains\host-python'
& $uv python install --no-bin 3.14.7
$backendPy = 'C:\Program Files\WorkBuddy\versions\5.12.3\resources\vendor\python\python.exe'
& $uv venv --python $backendPy backend/.venv
& $uv pip sync --python backend/.venv/Scripts/python.exe backend/requirements.txt
```

若 WorkBuddy 更新了它的 Python 路径，将 `$backendPy` 改为可用的 Python 3.13。GitHub 直连不可用时，可对本次 fetch 使用 `git -c http.proxy=http://127.0.0.1:2080 fetch --prune origin`。

## ESP32-P4 仅编译

使用新的短路径生成暂存树。`--variant m1 --timer-preview --learning-preview` 带入计时器和学习页。此配置使用默认学习预览，省略 NAS CA、配对摘要和真实家庭数据。仓库中的板级与分区文件保持原样。

```powershell
Set-Location G:\CLAW4\claw4-learning-habit-ai
$hostPy = 'G:\CLAW4\toolchains\host-python\cpython-3.14.7-windows-x86_64-none\python.exe'
$env:IDF_PATH = 'G:\CLAW4\vendor\esp-idf'
$env:IDF_TOOLS_PATH = 'G:\CLAW4\toolchains\idf61'
$idfPy = "$env:IDF_TOOLS_PATH\python_env\idf6.1_py3.12_env\Scripts\python.exe"
# 在系统 Git 不在 PATH 时复用 WorkBuddy Git。
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    $env:Path = "C:\Program Files\WorkBuddy\versions\5.12.3\resources\vendor\PortableGit\cmd;$env:Path"
}
$stage = 'G:/CLAW4/v6/smoke-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
& $hostPy -B -X utf8 tools/v6/stage_device.py --upstream G:/CLAW4/vendor/xiaozhi-esp32 --destination $stage --variant m1 --timer-preview --learning-preview
if ($LASTEXITCODE) { throw '固件暂存失败' }
& $idfPy -B -X utf8 tools/v6/build_device.py --source $stage --idf $env:IDF_PATH --tools $env:IDF_TOOLS_PATH --variant m1
```

ESP-IDF 与组件下载可在当前窗设置 `$env:HTTPS_PROXY = 'http://127.0.0.1:2080'`。本机核对了 28 个 ESP-IDF 递归子模块、67 个 IDF Python 包及 P4 编译器 SHA-256。首次应用本地 Wi-Fi 覆盖时，ESP-IDF 会按新清单重新解析组件。构建脚本保留新清单的哈希，从仓库锁恢复依赖版本和内容哈希，再配置、编译并验证组件锁。已有完整构建且应用了 Wi-Fi 本地覆盖的暂存树可对相同源码用 `--incremental` 再构建。

2026-12-09 在 `G:\CLAW4\v6\smoke` 从已配置的暂存树以 `--incremental` 恢复后构建通过。组件锁、端点与本地 Wi-Fi 的 23 个文件通过校验。编译数据库确认选中本地 `wifi_manager.cc`，并编译了学习预览、今日任务与学习配对代码。`esptool image-info` 确认 `build\xiaozhi.bin` 的目标为 ESP32-P4，大小为 4,973,136 字节，SHA-256 为 `03776212df838b57bc7e0449893db32832a3fc3711e04dcbdda6a3c6d9062b9d`。构建日志为 `out/local/esp32p4-pinned.log`。

## 真机语音闹钟取证

本机 Espressif USB 串口在本轮枚举为 `COM3`。重插后先用 `serial.tools.list_ports` 重新确认 Espressif `VID:PID=303A:1001`。用既有采集脚本打开串口，只读、保持 DTR/RTS 低电平，默认不复位。采集文件留在 Git 忽略的 `out/local` 下。

```powershell
Set-Location G:\CLAW4\claw4-learning-habit-ai
$py = 'G:\CLAW4\toolchains\idf61\python_env\idf6.1_py3.12_env\Scripts\python.exe'
& $py -B -X utf8 -m serial.tools.list_ports
$outDir = 'out/local/usb-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
New-Item -ItemType Directory -Force $outDir | Out-Null
& $py -B -X utf8 tools/v6/m1_continuous_capture.py --port COM3 --output "$outDir\alarm.raw" --index "$outDir\alarm-index.jsonl" --state "$outDir\alarm-state.json" --max-seconds 600 --stop-file "$outDir\alarm.stop" --post-stop-seconds 3
```

屏侧确认设闹钟后的提示及闹钟显示，到点确认实际响铃。串口的 `RINGER active` 和 `RINGER clip` 可用于对时和确认固件播放路径。需要提前结束时，从另一个窗口在本次采集目录创建空的 `alarm.stop`。采集时缺少启动 ELF 标记则保留固件身份待验证。

## 验收边界

- 本地真实进程为 FastAPI/SQLite 与 Vite。已在浏览器用合成家长会话登录，学习记录页显示 1 条 25 分钟的合成完成记录。另核对跨源访问与 Vite `/api` 代理，PWA 31 项测试、类型检查和本地构建通过。
- 后端健康检查通过。既有学习闭环经真实回环 HTTP 运行，覆盖家长建任务、合成设备配对和获取任务、批量上报、重复投递幂等、家长查看完成记录，以及第二家庭访问隔离。后端 pytest 81 项、V6 主机回归 278 项、原生学习核心 CTest 10 项通过。语音闹钟主机回归使用本地测试夹具。
- NAS 承载小智配置入口 `7443`、语音 WebSocket `7444`、ASR、LLM、TTS，以及配对后的家庭后端 HTTPS `8743`（NAS 回环）、`8744`（设备入口）。本机到 `7443`、`7444`、`8744` 的 TCP 探针均通过，`7443` 的配置入口返回 HTTP 200。未对 NAS 写入或改动配置。
- 看板已有候选 15 学习页退出、小智对话的真机反馈，以及一分钟口语闹钟的服务端验证。本轮用户说出测试口令后确认屏幕已显示、到点听见响铃。COM3 只读采集记录北京时间 21:53:09.030 进入 `speaking`，21:55:01.326 进入 `RINGER active`，播放 8 次，21:55:11.215 收到停铃确认，随后退出响铃。采集未覆盖启动 ELF，也未做重启持久化验证。原始日志留在 `out/local/usb-20261208`，SHA-256 为 `b72e6d2e5538108e3172301d9e8a817a04cf36c024df6ab424cef8e1ca6fe564`。
