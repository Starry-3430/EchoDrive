# EchoDrive 部署与运行指南

本文从下载源代码压缩包开始，到在 Windows 或其他 SMB 客户端上访问共享、上传文件结束。

- 验证设备：iPad4,1（iPad 4）/ iOS 12.5.8 (16H88) / arm64 / unc0ver 越狱
- 构建主机：x86_64 Ubuntu（验证环境为 Ubuntu 26.04、gcc 15.2）
- Samba：4.10.18（arm64 iOS 交叉编译）
- 示例 IP：`192.168.137.240`，请替换成你的 iPad 地址 `<IPAD_IP>`
- SSH 用户：`root`；SMB 用户：`mobile`

> 本文在 iPad4,1 / iOS 12.5.8 上验证。其他设备或 iOS 版本可能需要修改交叉编译答案和工具链；见文末“设备差异”。

## 0. 准备

### 0.1 Ubuntu 构建机

Samba 4.10 自带的 waf 使用了 Python 的 `imp` 模块（3.12 起移除），因此需要使用 **Python 3.10**。Theos 的安装方式见官方文档（https://theos.dev/docs/installation；Linux 主机 + iOS SDK）；本流程验证时使用：

- `THEOS=$HOME/theos`
- `$THEOS/toolchain/linux/iphone/bin/clang`（clang 13）
- `$THEOS/sdks/iPhoneOS16.5.sdk`

若 Theos 没有 `iPhoneOS16.5.sdk`，`samba-cross-probe.sh` 会自动改用 `$THEOS/sdks/` 下最新的 `iPhoneOS*.sdk`。

```bash
sudo apt update
sudo apt install -y build-essential git curl ca-certificates patch tar file pkg-config bison flex

# 用 uv 安装 Python 3.10（如果系统里已经有 python3.10，可跳过）
curl -LsSf https://astral.sh/uv/install.sh | sh
export PATH="$HOME/.local/bin:$PATH"
uv python install 3.10
export PYTHON="$(uv python find 3.10)"
"$PYTHON" --version        # 应为 3.10.x

export THEOS="$HOME/theos"
export SAMBA_PROBE_DIR="$HOME/samba-probe"
test -x "$THEOS/toolchain/linux/iphone/bin/clang" && echo "clang: OK"
ls -d "$THEOS"/sdks/iPhoneOS*.sdk
```

### 0.2 iPad 准备

- 已越狱（unc0ver）并安装 OpenSSH，可从 Ubuntu 通过 `ssh root@<IPAD_IP>` 登录。
- 首次部署前请修改 SSH 口令：`passwd root`、`passwd mobile`，不要使用默认口令。
- 确认 iPad 的 Wi-Fi 地址，下文用 `<IPAD_IP>` 表示。Ubuntu 上先设好变量：

```bash
export IPAD_IP=192.168.137.240      # 改成你的 iPad 地址
```

## 1. 下载源代码压缩包

```bash
cd ~
curl -L -o echodrive-v0.2.0-phaseD.tar.gz \
  https://github.com/Starry-3430/EchoDrive/archive/refs/tags/v0.2.0-phaseD.tar.gz
tar xzf echodrive-v0.2.0-phaseD.tar.gz
cd EchoDrive-0.2.0-phaseD
```

也可以从 GitHub Release 页面的 **Source code (tar.gz)** 下载同一个源码包。后面的命令都假设当前目录是解压后的 `EchoDrive-0.2.0-phaseD`。

## 2. 构建 EchoDrive daemon

```bash
export THEOS="$HOME/theos"
export PYTHON="$(uv python find 3.10)"
./scripts/build.sh
```

构建会生成并签名：

- `.theos/obj/debug/arm64/echodrive`：生产用的 EchoDrive Daemon（`--daemon` 模式）
- `.theos/obj/debug/echodrive-systest`：原来的 System Test / 回显服务二进制

## 3. 构建 Samba 4.10.18（arm64 iOS）并打包

### 3.1 下载源码并做原生探测

```bash
export PYTHON="$(uv python find 3.10)"
export THEOS="$HOME/theos"
export SAMBA_PROBE_DIR="$HOME/samba-probe"

SAMBA_VERSIONS=4.10.18 ./scripts/samba-probe.sh
```

脚本会：

- 从 `download.samba.org` 下载 `samba-4.10.18.tar.gz` 并解压到 `$SAMBA_PROBE_DIR/samba-4.10.18`；
- 运行 configure `--help` 和一次原生 configure（只用于生成宿主工具）。

期望看到 `native configure OK`。`SAMBA_VERSIONS=4.10.18` 是为了不额外下载 4.11.17。

### 3.2 构建宿主工具

```bash
./scripts/samba-host-tools.sh
```

Samba 4.10 的 `use_hostcc` 已失效，`asn1_compile` / `compile_et` 会被编成 arm64。这个脚本在原生树里用宿主 gcc 构建这两个工具，放到 `$SAMBA_PROBE_DIR/hostbin/`，并处理 glibc 2.35+ 下的 `memset_explicit` 兼容问题。

### 3.3 交叉 configure

```bash
./scripts/samba-cross-probe.sh
```

脚本会创建 Theos clang wrapper、复制交叉构建树、应用 `smb/patches/` 里的补丁，再用 `--cross-compile --cross-answers=...` 配置。

期望看到：

```text
CROSS CONFIGURE: OK
unanswered    : 0
```

首次运行会把 `smb/cross-answers-4.10.18-ios.txt` 复制到 `$SAMBA_PROBE_DIR/cross-answers.txt`。如果出现 `unanswered`，按提示回答后重跑；模板答案来自 iPad4,1，其他设备可能需要改设备相关答案。

### 3.4 构建并打包

```bash
./scripts/samba-build.sh smbd/smbd,nmbd,pdbedit,smbpasswd
./scripts/samba-package-ios.sh
```

期望：

- `samba-build.sh` 最后输出 `'build' finished successfully`；
- `samba-package-ios.sh` 输出 `binaries: 4   libs: 98`、`no build-tree references remain`，并生成：
  `$SAMBA_PROBE_DIR/echodrive-samba-4.10.18-ios.tar.gz`（约 7.5 MB）。

包内是 `ios-package/bin/{smbd,nmbd,smbpasswd,pdbedit}` 和 `ios-package/lib/`（依赖闭包）。install name 已改写为 `@loader_path`，并已用 `ldid` 签名。

## 4. 在 iPad 上安装

### 4.1 创建目录

登录 iPad：

```bash
ssh root@$IPAD_IP
```

在 iPad 上执行：

```sh
mkdir -p /usr/local/samba /usr/local/bin
mkdir -p /var/mobile/Media/EchoDrive/.system/samba
for d in private lock state cache log run ncalrpc; do
    mkdir -p "/var/mobile/Media/EchoDrive/.system/samba/$d"
done
mkdir -p /var/mobile/Media/EchoDrive/Public

chown -R root:wheel /usr/local/samba /var/mobile/Media/EchoDrive/.system/samba
chown mobile:mobile /var/mobile/Media/EchoDrive/Public
exit
```

### 4.2 上传 Samba 程序和配置

回到 Ubuntu，仍然在 EchoDrive 仓库根目录：

```bash
scp "$SAMBA_PROBE_DIR/echodrive-samba-4.10.18-ios.tar.gz" root@$IPAD_IP:/tmp/
ssh root@$IPAD_IP 'cd /tmp && rm -rf ios-package && tar xzf echodrive-samba-4.10.18-ios.tar.gz && cp -a ios-package/bin ios-package/lib /usr/local/samba/ && rm -rf ios-package'
ssh root@$IPAD_IP 'chown -R root:wheel /usr/local/samba'

scp config/samba/smb.conf root@$IPAD_IP:/var/mobile/Media/EchoDrive/.system/samba/smb.conf
scp config/samba/echodrive-dfree root@$IPAD_IP:/usr/local/samba/bin/echodrive-dfree
scp config/samba/quota.conf root@$IPAD_IP:/var/mobile/Media/EchoDrive/.system/samba/quota.conf
ssh root@$IPAD_IP 'chmod 0755 /usr/local/samba/bin/echodrive-dfree; chmod 0644 /var/mobile/Media/EchoDrive/.system/samba/smb.conf /var/mobile/Media/EchoDrive/.system/samba/quota.conf'
```

注意用 `cp -a ... bin ... lib` 而不是 `mv ios-package/bin`：包目录里还有隐藏文件，直接移动后再删目录可能留下残留。

### 4.3 创建 SMB 用户

```bash
ssh -t root@$IPAD_IP \
  '/usr/local/samba/bin/smbpasswd -c /var/mobile/Media/EchoDrive/.system/samba/smb.conf -a mobile'
```

按提示输入两遍新的 SMB 口令。这个口令只用于 Samba，和 iPad 的 SSH 口令互相独立；不要与 SSH 共用。

验证（可选）：

```bash
ssh root@$IPAD_IP \
  '/usr/local/samba/bin/pdbedit -s /var/mobile/Media/EchoDrive/.system/samba/smb.conf -L'
```

应能看到 `mobile:501:Mobile User`。

### 4.4 安装 EchoDrive Daemon 和 LaunchDaemon

回到 Ubuntu 的仓库根目录执行：

```bash
IPAD_HOST="$IPAD_IP" ./scripts/deploy-daemon.sh
```

如果没配置 SSH 公钥，脚本会要求输入 root 的 SSH 口令。它会：

- 上传签名的 `echodrive` 到 `/usr/local/bin/echodrive`；
- 上传 `/Library/LaunchDaemons/com.echodrive.daemon.plist`；
- 卸载并删除旧的 `com.echodrive.smbd`（如果存在）；
- 清掉旧 smbd，加载 `com.echodrive.daemon`，由 daemon 启动并监督 smbd。

检查服务（脚本最后也会打印）：

```bash
ssh root@$IPAD_IP 'launchctl list | grep -i echodrive; ps -o pid,args -ax | grep -E "echodrive --daemon|smbd -F" | grep -v grep; tail -n 5 /var/log/echodrive-daemon.err.log'
```

正常应看到 `echodrive --daemon ...` 和 `smbd -F --no-process-group ...`，Samba 日志 `smbd.log` 里也会有 `daemon_ready`。

手动停止/启动：

```bash
ssh root@$IPAD_IP launchctl unload -w /Library/LaunchDaemons/com.echodrive.daemon.plist
ssh root@$IPAD_IP launchctl load -w /Library/LaunchDaemons/com.echodrive.daemon.plist
```

### 4.5 可选：设置共享显示容量

`config/samba/quota.conf` 里的 `SHARE_QUOTA_GB=0` 表示显示 iPad 真实卷容量。改成需要的 GiB 数（例如 `64`）后，客户端看到的容量会变成 64 GiB，“已用”= `Public` 目录的 `du` 值。该设置最多 30 秒后生效，无需重启 smbd；它只是**显示层**，不是硬限额。

## 5. 从 Windows 访问并上传文件

在 Windows 上打开**普通权限**（非管理员）的 PowerShell。以管理员身份映射的网络盘不会出现在普通资源管理器里。

```powershell
$ipad = "192.168.137.240"        # 改成你的 iPad 地址

# 1) 连接并弹出密码输入（注意末尾的 * 表示交互输入密码）
net use "\\$ipad\Public" /user:mobile *

# 2) 映射为 Z: 盘（按提示再次输入 SMB 口令）
net use Z: "\\$ipad\Public" /user:mobile * /persistent:yes

# 3) 打开资源管理器
explorer Z:
```

现在把文件拖到 Z:，或者用命令行验证：

```powershell
copy .\test.txt Z:\
dir Z:\
```

文件会出现在 iPad 的 `/var/mobile/Media/EchoDrive/Public/` 下，属主是 `mobile:mobile`。

### 常见问题

- **提示“用户名或密码不正确”且不弹输入框**：Windows 复用了旧的 SMB 会话。先清理再显式连接：

  ```powershell
  net use * /delete /y
  net use "\\$ipad\Public" /user:mobile *
  ```

  仍不行时注销 Windows 重新登录，或 `cmdkey /add:$ipad /user:mobile /pass:"你的SMB口令"`。
- **`Z:` 在“此电脑”里看不到**：你可能是在管理员 PowerShell 或管理员 `cmd` 里映射的。换普通权限的 PowerShell（或在资源管理器里用“映射网络驱动器”并勾选“使用其他凭据连接”）。
- **“找不到网络路径”**：确认 `$ipad` 是 iPad 的 Wi-Fi 地址，并确认服务在运行：

  ```bash
  ssh root@$IPAD_IP 'launchctl list | grep echodrive; ps -o pid,args -ax | grep -E "echodrive --daemon|smbd -F" | grep -v grep'
  ```
- **修改过 SMB 口令后旧会话仍然能访问**：改口令不会踢掉已建立的会话；在 iPad 上 `killall smbd`，EchoDrive Daemon 约 5 秒后会重启 smbd，之后重新连接。
- **共享容量显示不对**：见 4.5 的 `quota.conf`。

### 其他 SMB 客户端

- **iPhone / iPad 的“文件”App**：浏览 → 连接服务器 → `smb://<IPAD_IP>/Public`，选“注册用户”，用户名 `mobile`，密码为 SMB 口令。
- **macOS Finder**：`Cmd+K`，输入 `smb://<IPAD_IP>/Public`。
- **Android**：使用支持 SMB2/SMB3 的文件管理器，主机 `<IPAD_IP>`，共享名 `Public`，用户 `mobile`。

服务器的 `server min protocol = SMB2_02`，只接受 SMB2/SMB3（SMB1 已禁用）；guest 访问已关闭。

## 6. 设备差异与已知限制

- 只在 **iPad4,1 / iOS 12.5.8 / unc0ver** 上验证。其他设备型号、其他 iOS 版本、其他越狱环境需要重新验证。
- 交叉编译答案（`smb/cross-answers-4.10.18-ios.txt`）包含 iPad4,1 的设备信息；其他设备如出现配置检查不匹配，需要更新 `$SAMBA_PROBE_DIR/cross-answers.txt`。
- 验证环境是 Theos 的 Linux toolchain（clang 13）+ `iPhoneOS16.5.sdk`；工具链或 SDK 版本不同可能带来编译差异。
- Samba 4.10.18 是 2019 年的版本，上游已停止支持；使用前请自行评估安全风险。
- 仓库不包含 Samba 源码或二进制；发布包只提供构建脚本与补丁，需要从 samba.org 获取源码。
- `nmbd` 没有启动，不能按 NetBIOS 名称浏览；`testparm` 目标没有构建。
- 重启 iPad（unc0ver 重启后需重新越狱）；LaunchDaemon 已配置 `RunAtLoad`，重新越狱后由 launchd 加载。

## 7. 许可

- EchoDrive 自身代码：MIT（`LICENSE`）。
- `smb/patches/` 是对 Samba 4.10.18 的补丁，按 GPLv3 授权；构建脚本会从 `https://download.samba.org/pub/samba/stable/` 获取源码并应用补丁。
