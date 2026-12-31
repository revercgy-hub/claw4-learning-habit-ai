# 拍照录题 · 2026-12-30

## 2026-12-31 自适应亮度与文档增强

[自适应固件](M2_LA_11_PHOTO_QUALITY_BUILD.json) 以 120 为起点，在 60 至 156 之间按纸面亮度调节 OV2710 自动曝光目标。中心区采样，每 12 帧估算一次 RGB 三通道纸白，取景和成片都用查表校正。拍摄瞬间重新测量。低光、低细节和反光提示仅供参考，不阻止保存。该方式适合白纸，彩色底纹、极暗场景和大面积实色可能影响测量。继续禁用不兼容的预编译控制器。镜头光学焦距未改动，软件不能补回丢失的笔画。

[加速器增强适配](https://github.com/revercgy-hub/learning-accelerator/commit/ee9b840) 在 NAS 本地生成灰度文档图，网页可切换彩色原图。建议核对浅色铅笔、彩色图形和数学符号。原图不变，增强图按需计算，不自动发送给外部识别服务。正式更新前已在独立卷备份数据、源码、配置与镜像。通过断网夹具、1080p 图片读取、权限和学生隔离复核。旧样张同一块纸面灰度中位数从 93 提到 251，范围 0 到 255。该数值仅描述网页输出，不代表相机曝光或 OCR 准确率。旧图中的小字仍有虚焦。

## 正式联调进展

2026-12-31 已接入正式家庭拍照服务并实测入箱，见 [家庭 NAS](FAMILY_NAS.md)。下文按阶段保留隔离测试与故障记录。

## 2026-12-31 真机勘误

首版 11a3d9da 已停用。ESP32-P4 v1.3 在识别 OV2710 后执行 create_ipa_array 时遇到非法指令。该镜像仍保留作故障追踪，不能作为恢复镜像。回滚基线是此前的家庭版 a68b62d9。修订配置保留硬件 ISP，禁止启动可选的自动图像处理控制器。构建验证同时核对配置和 ELF，避免重新引入该代码路径。拍摄亮度和色彩需另行验收。

## 视频流启动失败与修订

e93ea1f3 真机已识别 OV2710，启动 CSI 时报告 dw_gdma_install_channel_interrupt 分配失败、stream_on error=16。屏幕 DPI 和摄像头 CSI 使用同一 DW-GDMA 私有中断组。原厂 camera_worker_task 固定在 CPU0，移植时用的 xTaskCreate 允许任务迁移。现以屏幕初始化核心为准固定相机任务，保持申请和清理在同一核心。保留硬件 ISP 和原先的控制器禁用规则。

串口按 stream_core / display_core、preview_ready=1、frame_capture=1 依次检查任务所在核、完整取景帧和编码。只有清理成功且用户确认画面正常才算通过。启动丢帧最多允许连续七帧，第八帧仍无效则退出。短帧不可交给显示或编码器。

## 校正方向与亮度

DMA 版首次取景后用户报告蓝屏，同时串口失联。再次连接后采到 1920 × 1080、cleanup_error=0，用户确认第二次未重启。首次蓝屏无异常地址，原因仍未证实。

[校正固件](M2_LA_11_PHOTO_LIGHT_BUILD.json) 以 OV2710 的 AE 目标 84 代替 48，并用同一条曲线提亮中间调。镜头按原厂方向旋转 180°。快门仅使用完整帧，停流后在仍然映射的帧缓冲区校正整图并编码，随后解除映射。相机任务栈从 10 KiB 增至 16 KiB。串口 exposure=84 表示传感器控制请求成功，实际亮度仍需看屏确认。photo_pixels_test.cc 核对整张照片的像素顺序、取景中心采样与明暗范围。请以纸张上不对称的文字或箭头检查方向，并连续重拍观察稳定性。

## 预览刷新

[亮度版实拍](M2_LA_11_PHOTO_LIGHT_BOOT.json) 确认 AE 目标设置成功并收到 1080p 编码完成事件。用户仍报告取景卡顿与上传未确认。正式相册接口未部署，旧版没有上传状态码日志，不把该照片算作入库。

[刷新优化构建](M2_LA_11_PHOTO_SMOOTH_BUILD.json) 保留 1080p，移除取帧后的 40 ms 延迟，使用三个 640 × 360 缓冲区，锁内仅交换下标，显示任务每 33 ms 检查新帧。比旧版多用 460800 字节 PSRAM。preview_updates 是提交给 LVGL 的更新次数，不能当作面板实测帧率。上传失败的日志仅保留 HTTP 状态。

## 使用与数据

1. 同步家庭学生，在学习打卡底部选择拍照录题，核对姓名后选择单题或整页。相机按需开启，640 × 360 预览，拍摄后关停。返回或重拍不提交，快门切换到确认按钮时有 600 ms 防连点保护。
2. 确认后才向配置的家庭 HTTPS 地址发送 JPEG，沿用设备认证。按学生、学习日和工作区版本校验，冲突时返回刷新。照片最多 1 MiB，无 SD 卡副本。网络异常可重试，退出无法撤回已发出的请求。
3. 网页选择同一学生，在错题本打开 Claw4 待整理，裁剪并手动填写，或主动配置识别后核对。照片本身不计入错题、打卡或学习币。整理后重新同步，符合章节与复习规则的单选题才下发。整页不保证自动拆题，其他题型留在网页。
4. 上传成功更新工作区版本。每名学生最多 30 张待整理。整理后家庭存储仍保留照片，完成标记不会删除原图。

## 本机复核

两个仓库均使用 codex/la10-family-check。G:\CLAW4\v6\pic2 是独立暂存，复用 la09 的 M1、ESP-IDF 6.1、家庭连接与受审组件。新建暂存时从本提交导出完整 board，包含 photo_capture.h、photo_session.h 和 photo_pixels.h。首次配置追加 tools/v6/photo.sdkconfig.defaults，若继承旧 sdkconfig 则在副本中启用 OV2710 并将同名配置按该文件逐项更新，确保自动控制器禁用。保留原 build/xiaozhi-build.sdkconfig.defaults。配置后核对锁文件和本地 Wi-Fi 覆盖。

下列 PowerShell 复跑现有暂存。lf 是本次 Git 索引的独立导出，文件换行按原暂存清单还原为 CRLF 或 LF，验证要求字节哈希一致。代码变更后需重新暂存和导出。

```powershell
Set-Location G:\CLAW4\la10
. ../la08/out/la/dev.ps1
$env:CLAW4_S02_CXX=(Resolve-Path ../la08/out/host-zig/zig-cxx.cmd)
$env:CLAW4_S02_OUT=Join-Path $env:TEMP ("claw4-"+[guid]::NewGuid())
python -m unittest discover -s tools/v6 -p 'test_*.py'
& ./tools/v6/test_family_wire.ps1 -Accelerator ../accelerator10 -Python ../la08/backend/.venv/Scripts/python.exe -Zig ../la08/out/host-zig/ziglang/zig.exe
@'
import os,sys,subprocess
from pathlib import Path
sys.path.insert(0,'tools/v6')
from build_device import environment
env=environment(Path(os.environ['IDF_PATH']),Path(os.environ['IDF_TOOLS_PATH']))
p=Path('../v6/pic2')
with open('../la08/out/la/photo-pinned.log','w') as l:
 if (p/'dependencies.lock').read_text()!=Path('../v6/la09/dependencies.lock').read_text():sys.exit(9)
 sys.exit(subprocess.call(['ninja','-C','build','-j6'],cwd=p,env=env,stdout=l,stderr=l))
'@|& $idfPy -

if ($LASTEXITCODE) { throw 'build failed' }
$lf="$priv/photo-test/lf"; & $idfPy "$lf/tools/v6/verify_accelerator_build.py" --source ../v6/pic2 --ca "$priv/family-live/ca.pem" --origin https://192.168.3.100:8744 --live-table "$priv/partition.bin" --require-photo
```

[DMA 修订构建](M2_LA_11_PHOTO_DMA_BUILD.json) 仅验证 ota_0，不能写入较小的 ota_1。[前版启动记录](M2_LA_11_PHOTO_FIX_BOOT.json) 仅验证启动与学习同步。

## 网关与加速器

- [加速器适配和隔离测试](https://github.com/revercgy-hub/learning-accelerator/tree/fd52b1aaa7227f0903ff5e054cdcd7894280ec30/deploy/claw4-photo) 针对已含网页照片导入的现场源码副本，当前 Git 分支不含完整现场功能，不能整包覆盖。
- 在源码副本执行 `python tools/v6/stage_photo_gateway.py --gateway gateway.py --gate gate.cjs --backend backend/app --out bridge`。保留设备认证、本机入口和原有路由，仅增加照片 POST。不会安装或重启服务。
- NAS 测试目录 claw4-photo-dev-01，镜像 claw4-photo-dev:04-local，ID 8f7ac691b5cd11d5d95b8c14239434201d8acdfc416fa43c5118888afc299d21。smoke.mjs 使用断网容器。另用 FastAPI TestClient、临时 SQLite 和仅绑定 127.0.0.1 的 33177 端口验证设备认证与 Next 转发。容器已停止。
- V6 主机 281 项、跨仓 C++ 和后端 90 项通过。合成 1080p 图验证了重试、并发、授权撤销和学生隔离。网页确认用存储接口模拟。未进行浏览器点击、外部识别或实拍。

## 下一步验收

先用印刷测试题查取景方向、清晰度、重拍、连点、闹钟打断、屏幕与触摸恢复。再用隔离学生验收断网重试、换学生、跨日冲突、网页整理和设备复习。正式更新前另行确认授权、备份并核对回滚镜像。
