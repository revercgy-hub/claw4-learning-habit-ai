# Claw4 学习终端接手指南

## 可直接发给开发 AI 的指令

> 请先读取 https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1 及 Claw4 的 docs/v6/START_HERE.md。拉取 revercgy-hub/claw4-learning-habit-ai 和 revercgy-hub/learning-accelerator 两个仓库的最新 main，记录两端 SHA，从 Claw4 main 新建工作分支。续接 M2-LA-08，补齐跨层异常、稳定性和回归验证，再按授权推进 M2-LA-09 构建准备。复用已有成果，按 CODE / HOST / BUILD / DEVICE 回填证据。未经另行授权不刷机、不改配对或正式 NAS、不使用真实学生数据、不合并发布。

## 获取代码

新环境可直接运行以下命令。已有仓库先检查工作区，确保本地修改得到保留。干净的 main 可执行 `git pull --ff-only origin main`。不要用旧分支覆盖 main。

```sh
git clone --branch main https://github.com/revercgy-hub/claw4-learning-habit-ai.git
git clone --branch main https://github.com/revercgy-hub/learning-accelerator.git
git -C claw4-learning-habit-ai rev-parse HEAD
git -C learning-accelerator rev-parse HEAD
git -C claw4-learning-habit-ai merge-base --is-ancestor 60627c28 HEAD
git -C learning-accelerator merge-base --is-ancestor 8d05136 HEAD
```

先读 [协作规则](../../AGENTS.md)、[V6 看板](V6_TASK_BOARD.md)、[Issue #1](https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1)、[协议适配方案](V6_LEARNING_ACCELERATOR_PLAN.md) 和 [学习加速器设备协议](https://github.com/revercgy-hub/learning-accelerator/blob/main/docs/Claw4设备接口.md)。若历史记录指向 codex/v6-windows-local、codex/v6-learning-accelerator-v1 或学习加速器的联调分支，以两仓库 main 为本专项接手基线。旧路径和旧设备证据仅作参考。当前任务安排不变更硬件和部署授权。

## 复核与执行

- 先核对[已有交付报告](https://github.com/revercgy-hub/claw4-learning-habit-ai/issues/1#issuecomment-8109068250)和可复用产物。M2-LA-00～07 已有实现及主机交付记录。保留既有学习面板、认证、校时、专注、离线事件队列和提醒，不重建同类模块。
- 在 Claw4 根目录运行下列只涉及主机的检查。它们验证源码边界和暂存逻辑，不能证明固件可用。
```sh
python tools/v6/baseline.py
python -m unittest discover -s tools/v6 -p test_baseline.py
python -m unittest discover -s tools/v6 -p test_stage_device.py
```
- 在学习加速器独立目录执行 `npm ci`、`npm run build`、`node scripts/verify-claw4.mjs`。使用临时合成档案。查阅 Claw4 的 tools/v6/verify_isolated_accelerator_e2e.py 和 tools/v6/run_accelerator_lvgl_fixture.py 所需的编译器、字体、LVGL 与后端环境。不要将线上令牌、真实档案或个人路径写入提交。
- M2-LA-08 先补会话、代理、服务回执的跨层验证，关注写入结果不确定、闹钟抢占、迟到回包、断网恢复、长时间运行和内存。v1 在线提交不得放入旧队列自动重放。
- M2-LA-09 核对 ESP-IDF 6.1、上游固定提交、m1 暂存参数、学习与计时面板、测试 CA 和端点配置。获准后构建，提交可复现命令、镜像摘要、大小和分区评估。M2-LA-10 等待真机明确授权。
- 各阶段分别提交分支与 SHA、改动清单、测试记录、仍未验证的路径及后续工作。按 CODE / HOST / BUILD / DEVICE 区分证据，更新 Issue #1。
