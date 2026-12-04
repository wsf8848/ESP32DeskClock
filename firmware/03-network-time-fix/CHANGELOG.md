# Changelog

## 0.3.0 — 2026-10-15（诊断候选）
- 修正SNTP备用源与编译MAX_SERVERS=1不匹配，配置3源并30秒轮换初同步重试。
- 首次网络校时及DNS/HTTPS结果诊断，不记录凭据。
- 从02已实机双状态UI/稳定性基线复制；11项电脑回归通过。
- 不改变320×240UI设计，新增烧录后需重新抓屏回归。

- 新增临时UDP端口NTP探针，验证server mode/stratum/leap/originate nonce与时间范围后才校时；DNS/UDP故障诊断不把PC探测当设备证据。
