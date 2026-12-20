# Changelog

## v0.2.0-phaseD — 2026-12-20 — experimental pre-release

首个公开预发布版本。只在一台设备上验证过：**iPad4,1 (iPad 4) / iOS 12.5.8 (16H88) / arm64 / unc0ver 越狱**。这是实验性开发者版本，其他设备与 iOS 版本未验证。

### Added

- 阶段 A 系统测试（73 项，0 失败）与阶段 B 回显服务验证。
- Samba 4.10.18 的 arm64 iOS 交叉编译链路：
  - 宿主编译 `asn1_compile` / `compile_et`；
  - 6 个补丁（waf cross-answers 与 iOS 兼容修复：`system()`、YP/NETGROUP、目标系统探测等）；
  - 设备相关的 cross-answers 文件；
  - `scripts/samba-probe.sh`、`samba-host-tools.sh`、`samba-cross-probe.sh`、`samba-build.sh`、`samba-package-ios.sh`。
- iOS 可执行文件与库：`smbd`、`nmbd`、`smbpasswd`、`pdbedit` 加 98 个 dylib；install name 改写为 `@loader_path`，全部用 `ldid` 签名。
- iPad 上的 SMB 服务验证：Windows 11 协商 SMB3_11、NTLMv2；impacket 验证 SMB2.0.2 与 SMB2.1；文件读写、建目录、删除、32 MB 文件 SHA-256 校验；Windows 映射为 Z:。
- 默认安全项：禁用 SMB1（`server min protocol = SMB2_02`）、禁止 guest、`map to guest = never`、`restrict anonymous = 2`、只绑定 `en0`。
- EchoDrive Daemon（`echodrive --daemon`）：
  - 启动并监督 `smbd -F --no-process-group`；
  - smbd 退出约 5 秒后重启；SIGHUP 重启 smbd；启动/退出清理残留 smbd；
  - 用独立进程组（`setpgid`）隔离 smbd，避免 Samba 的 `kill(0, SIGTERM)` 伤及守护进程。
- launchd：`com.echodrive.daemon`（`RunAtLoad` + `KeepAlive` + `ThrottleInterval 10`）；旧的 `com.echodrive.smbd` 已移除。
- 共享容量显示：`dfree command` + `quota.conf`（`SHARE_QUOTA_GB` 默认 0 = 真实卷；仅显示，不是硬限额）。
- 文档：系统测试矩阵、交叉编译说明、C2 真机记录、阶段 D 结构与验证、GPL/MIT 许可说明。

### Fixed

- Samba 4.10 交叉编译中遇到的 iOS/宿主环境问题（waf bug 13846、宿主工具、CoreFoundation、`system()` unavailable、YP 误检测、宿主 OS 误判等）。
- launchd 前台启动 smbd 的 `setsid()` 失败：使用 `--no-process-group`。
- samba 进程组导致守护进程被一起杀掉：为 smbd 调用 `setpgid(0,0)`。
- host 端头文件门禁加入 `ed_supervisor.h`。

### Known limitations

- 只在 iPad4,1 / iOS 12.5.8 / unc0ver 上验证；cross-answers、Theos 工具链与 SDK 都比较特定，其他设备/系统需要自行适配，无法保证一键复现。
- 阶段 E（远程访问）未实现。当前只应在可信局域网使用，**不要把 445 端口暴露到公网**。
- 没有硬配额；`SHARE_QUOTA_GB` 只影响客户端看到的容量与已用空间。
- 没有做整机冷启动验证（unc0ver 重启后需重新越狱）；已验证 launchd 的加载、守护进程被杀后的自动拉起与 smbd 看门狗。
- Windows 11 强制 `server max protocol = SMB2` 时 negotiate 失败（Samba 4.10 与 SMB3.1.1 negotiate 上下文的兼容问题）；默认 SMB3_11 正常。
- `nmbd` 未运行（不能按 NetBIOS 名称浏览）；`testparm` 目标未构建。
- 无 CI、无可复现构建产物；Samba 4.10.18 是较老的版本，上游已停止支持，请自行评估安全风险。
- 首次部署需自行创建 Samba 用户并设置强口令；使用越狱设备时请修改默认 SSH 口令。

### Licensing

- EchoDrive 自身代码：MIT（见 `LICENSE`）。
- Samba 4.10.18 及其补丁：GPLv3。本仓库包含对 Samba 的补丁与构建脚本，不包含 Samba 源码或二进制；构建时从 https://download.samba.org/pub/samba/stable/ 获取 `samba-4.10.18.tar.gz` 并应用 `smb/patches/`。
