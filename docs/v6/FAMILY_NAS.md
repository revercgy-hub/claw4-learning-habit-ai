# 异机联调与家庭 NAS · 2026-12-28

两个项目的常驻容器为 claw4-xiaozhi-v6（7443、7444）和 learning-accelerator-app-1（旧网页 53188、HTTPS 53189）。原有学习语音服务和配对文件保持原样。合成档案联调环境默认停机，停止期间真机访问 8744 会离线。不要修改固件地址来解决这个问题。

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
- 下一阶段先在隔离环境验证家庭身份映射。固件从 GET students 获取名单，选择后 GET 和 POST 均带 student，POST 的 JSON 也须一致。切换时清除预取、旧回执和未提交选择。403 清除本地选择，409 刷新后让用户重新确认。不要改用 demo 参数访问正式学生。
- 本轮已通过 88 项后端、279 项 V6 主机测试。NAS 验证了测试服务启停、TLS、未认证拒绝及禁止访问全量档案。未进行新一轮真机交互、刷机或正式家庭配对。
