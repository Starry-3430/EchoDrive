# EchoDrive

适用于旧版已越狱苹果设备的随身私人网盘。

把一台 iPad 4（iPad4,1 / iOS 12.5.8 / arm64）当作个人网盘服务端。

当前进度：**阶段 A（73/73）、阶段 B、C 通过；阶段 D 完成（EchoDrive Daemon 看门狗 + launchd 自启，`echodrive --daemon` 托管 smbd）；阶段 E（远程访问）尚未开始**。

> 当前版本：**v0.2.0-phaseD（实验性预发布）**，发布说明见 [CHANGELOG.md](CHANGELOG.md)。

真机基线（2026-12-20，iPad4,1 / iOS 12.5.8，以 `mobile` 身份运行）：

- 内核/机器：Darwin 18.7.0，arm64，`uname` 正常
- 硬件：2 CPU，0.95 GiB RAM
- 存储：约 119.21 GiB 的卷，可用 108.25 GiB
- 文件系统：`lstat` / `readdir` / `rename` / `statfs` / `realpath` 全部正常
- 回环 TCP：bind / listen / accept / send / recv / close 全部正常
- 阶段 A 输出：`RESULT: 73 checks, 0 failed`
- 阶段 B：回显服务可从 Windows 连接；连续 5 次连接、RST 断开、4 KiB 单行、停止后重启均通过，`RESULT: 0 failure(s)`

---

## 1. 这一阶段在验证什么

阶段 A 只回答一个问题：**iOS 12.5.8 上，文件系统、TCP、系统信息这三类接口到底能不能用，边界在哪。**

验证通过之前，任何关于 Samba 4.x 的移植都属于猜测。所以这里的每个测试项都对应一个具体 syscall 和一条可观察的 PASS 行。

---

## 2. 目录结构

```
EchoDrive/
├── Makefile                 Theos 构建入口（只在 Ubuntu 上跑）
├── include/                 公共头文件（路径/日志/文件系统/网络/系统信息）
├── daemon/                  EchoDrive 守护进程（System Test / --serve / --daemon 看门狗）
├── tests/                   头文件编译门禁与 41 项路径单元测试
├── config/
│   ├── samba/
│   │   ├── smb.conf         iPad 上验证过的 Samba 配置
│   │   ├── quota.conf       Public 共享显示容量（SHARE_QUOTA_GB）
│   │   └── echodrive-dfree  Samba dfree command 脚本
│   └── launchd/
│       └── com.echodrive.daemon.plist  EchoDrive Daemon 开机自启（托管 smbd）
├── smb/
│   ├── cross-answers-4.10.18-ios.txt  交叉 configure 答案
│   └── patches/             Samba 4.10.18 的 iOS 兼容补丁（0001–0006）
└── scripts/
    ├── build.sh / deploy.sh / deploy-daemon.sh / echo_client.py
    ├── samba-probe.sh       原生版本与依赖探测
    ├── samba-host-tools.sh  宿主编译 asn1_compile / compile_et
    ├── samba-cross-probe.sh 交叉 configure（补丁、答案、LDFLAGS）
    ├── samba-build.sh       构建 smbd/nmbd 等目标
    ├── samba-package-ios.sh 打包 + install_name 改写 + ldid 签名
    └── samba-flags.sh       公共 configure 参数
```

`packaging/` 仍未建（目前用 tarball 传递）；`build/` 与 `.theos/` 是构建产物，不入库。

---

## 3. 为什么这样分层

三层，按"能不能在 Windows 上验证"切分：

| 层 | 文件 | 依赖 | 能否在 Windows 上编译 |
|---|---|---|---|
| 纯逻辑 | `path.c` | `string.h` `stdlib.h` | **能**，`tests/run_host_tests.ps1` |
| 平台 | `fs.c` `net.c` `sysinfo.c` | Darwin syscall | 不能，只能在 Ubuntu 交叉编译 |
| 编排 | `main.c` `logger.c` | POSIX | 不能 |

这样做的收益很直接：路径穿越是整个项目最危险、也最容易写错的一段逻辑（`../`、绝对路径、符号链接逃逸），它现在可以在**没有 iPad、没有 Theos** 的情况下被单元测试反复验证。

同时这些模块是给未来的 Daemon 复用的，不是一次性测试代码：`main.c` 只是调用方。

---

## 4. 在 Ubuntu 上构建

> 环境：Ubuntu VM，`THEOS=/home/starry/theos`，已导出到 `~/.bashrc`。

```bash
cd ~/EchoDrive          # 或你放代码的位置
./scripts/build.sh
```

脚本做三件事：`make` → 在 `.theos/obj` 下定位产物 → `ldid -S` 签名，最后打印 `file` 结果。

期望看到 `Mach-O 64-bit arm64 executable`。若出现 `arm64e`，说明 `ARCHS` 被改过，**必须回退**：A7 不支持 arm64e。

不想用脚本时：

```bash
make
find .theos -name echodrive-systest -perm -u+x
$THEOS/bin/ldid -S <那个文件>
```

---

## 5. 部署与运行

> **完整部署步骤**（从下载源码包、构建 Samba、部署到 iPad，到在 Windows 上传文件）见 [DEPLOY.md](DEPLOY.md)。下面保留的是阶段 A 系统测试二进制的快速部署方式。

```bash
export IPAD_HOST=192.168.1.115      # 换成设备实际地址
IPAD_USER=mobile ./scripts/deploy.sh
```

默认以 `mobile` 身份运行，因为未来 Daemon 也应以这个权限运行；`IPAD_USER=root` 只用于对比两者对存储目录的实际访问差异。

其他可用参数：

```bash
IPAD_PORT=22 IPAD_DEST=/var/mobile/Media/EchoDrive/.system/bin \
  IPAD_HOST=... ./scripts/deploy.sh -- --root /var/mobile/Media/EchoDrive/Public --verbose
```

不带 `--root` 时，测试在 `$TMPDIR/echodrive-systest.XXXXXX` 下跑并在结束时删除，不会碰你的数据目录。

---

## 6. 阶段 A 覆盖矩阵

| 交接文档要求 | 实现位置 | 对应检查 |
|---|---|---|
| 创建文件 | `ed_fs_write_file` (O_CREAT) | `create + write + fsync` |
| 写入文件 | 同上 | 同上 |
| 读取文件 | `ed_fs_read_file` | `read back matches what was written` |
| 修改文件 | append / O_TRUNC | `appended data present at the end`、`overwrite replaced the old content` |
| 删除文件 | `ed_fs_remove` → `unlink` | `delete the file`、`deleted file really is gone` |
| 创建目录 | `ed_fs_mkdir_p` | `mkdir -p (nested)` |
| 遍历目录 | `ed_fs_list` → `readdir` | `parent lists the subdirectory 'b'`、`leaf lists 'hello.txt' as a file` |
| 获取文件大小 | `ed_fs_stat` → `lstat` | `file size matches payload` |
| 磁盘剩余空间 | `ed_fs_disk_space` → `statfs` | `volume reports a positive size`、`available space <= total space` |
| 创建 TCP socket | `ed_net_listen` → `socket` | `socket + bind + listen` |
| 绑定监听地址 | 同上 → `bind` | 同上 + `bound to the loopback address` |
| 监听端口 | 同上 → `listen` | 同上 + `kernel assigned an ephemeral port` |
| 接受连接 | `ed_net_accept` → `poll`+`accept` | `accept(2)`、`second accept` |
| 接收数据 | `ed_net_recv_exact` | `server received 4 KiB intact` |
| 发送数据 | `ed_net_send_all` | `server sends 4 KiB back`、`client received 4 KiB` |
| 正确关闭连接 | `ed_net_close` | `client close`、`server notices the client close` |
| 系统版本 | `ed_sys_uname` / `kern.osversion` | `uname(2)`、`kern.osversion readable` |
| 设备信息 | `ed_sys_device` → `sysctlbyname` | `hw.machine readable`、`hw.memsize > 0`、`hw.ncpu >= 1` |
| 进程信息 | `ed_sys_process` | `process info`、`pid > 0` |
| 运行用户 | `getuid` / `getpwuid_r` | `reported uid == getuid()`、`user name resolved` |
| 当前时间 | `ed_sys_time` | `wall clock formatting`、`timestamp looks like ISO 8601` |
| 路径穿越防护 | `ed_fs_resolve_under` | `rejects ../ escape`、`rejects an absolute path`、`rejects a symlink escape` |

退出码等于失败项数，`0` 才代表阶段 A 通过。最后一行会打印 `RESULT: N checks, M failed`。

---

## 7. 阶段 B：网络服务验证

iPad 上起一个最小 TCP 服务端：

```bash
./echodrive-systest --serve --bind 0.0.0.0 --port 48080
```

协议是行式的，便于抓包和手工测试：客户端发一行，服务端回 `ED-ECHO <长度> <原文>`。单行上限 8 KiB（不含换行），超长时回 `ED-ERR line too long` 并断开。

在 Windows / Ubuntu 上验证：

```bash
python scripts/echo_client.py 192.168.1.115 48080 --rounds 5
```

客户端覆盖：首次连接、连续多次连接、异常断开（RST）、4 KiB 单行。

已真机验证（2026-12-20）：客户端 `RESULT: 0 failure(s)`；服务端收到连续 5 次连接、RST 后仍存活；`Ctrl-C` 输出 `stopped after N connection(s)`，重启后仍可连接。

> **只用于局域网测试。** 这个端口没有任何认证，绝不能在路由器上做端口转发。

---

## 8. iOS 12 兼容性取舍

| 决定 | 原因 |
|---|---|
| `statfs` 而不是 `statvfs` | `sys/mount.h` 的 `statfs` 在 Darwin 上长期稳定，`statvfs` 虽存在但历史包袱多 |
| 只用 `sysctlbyname` 的稳定键 | `kinfo_proc` / `libproc` 的布局随内核版本变化，SDK 16.5 的头文件不保证与 18.7 内核一致 |
| 不用 `clock_gettime` | `gettimeofday` 在 iOS 12 上足够，且行为确定 |
| `SO_NOSIGPIPE` + 全局忽略 `SIGPIPE` | 客户端异常断连不能把服务端信号杀掉 |
| 只用 C99 / libc | 不引入任何第三方库，避免第一块多米诺骨牌 |
| `-std=gnu99` | Theos 默认标准在新旧 clang 间不一致，显式固定 |

`TARGET := iphone:clang:16.5:12.0` 里的 16.5 是 SDK，12.0 是部署目标。**SDK 新不代表 API 能在 iOS 12 用**，所以上面的取舍都是按最低部署版本写的。

---

## 9. 已经实现的防护

对应交接文档第七节：

- **路径穿越**：客户端路径只接受相对路径，`ed_path_join` 拒绝绝对路径，`ed_path_is_under` 按目录段边界比较（`/srv/backup2` 不算在 `/srv/backup` 内）。
- **符号链接逃逸**：`resolve_under` 用 `realpath` 解析后再校验，`root/evil -> /etc/passwd` 会被拒；写文件用 `O_NOFOLLOW`，不会顺着链接写到外面。
- **不递归删除**：`ed_fs_remove` 只删单个文件或空目录，代码里根本没有 `rm -rf` 式入口。
- **日志不落密码**：日志 API 只接受格式化字符串，调用侧约定不传凭据（阶段 A/B 没有任何凭据）。
- **默认只监听本机回环**：自检用 `127.0.0.1`；`--serve` 默认 `0.0.0.0` 但会打印警告，且需要显式启动。
- **不以 root 为前提**：测试默认以 `mobile` 运行，非特权端口（48080）。

---

## 10. 尚未验证的部分

阶段 A 已完成验证，以下是当前状态：

| 项目 | 状态 |
|---|---|
| 全部公共头文件可独立编译 | **已验证**：`tests/host_headers.c`，gcc 15.2 / Windows |
| 路径逻辑单元测试 | **已验证**：41 项全部通过，`pwsh -File tests/run_host_tests.ps1` |
| 在 Ubuntu 上交叉编译 | **已验证**：Theos + clang 13，产出 arm64 Mach-O |
| iOS 12 真机运行 | **已验证**：iPad4,1，`RESULT: 73 checks, 0 failed` |
| `fs.c` / `net.c` / `sysinfo.c` 编译 | **已验证**：`fs.c` 需要 `<stdio.h>` 才能拿到 `rename()` 声明，已修 |
| Theos 变量名（`_CFLAGS` / `_INSTALL_PATH`） | **已验证**：当前 Theos 版本接受 |
| `scripts/*.sh` 可执行位 | **已修复**：exFAT 上提交时丢了权限位，index 内已改为 `100755` |
| Samba 4.x | **已验证**：4.10.18 arm64 交叉编译；iPad 上 SMB2/SMB3 读写、LaunchDaemon 自启（见 §13） |

阶段 A 已经过 Ubuntu 交叉编译与 iPad 真机运行。阶段 B、C、D 均已真机验证（SMB2/SMB3、EchoDrive Daemon 看门狗与 launchd 自启）；尚未做整机重启实测，阶段 E（远程访问）未开始。

---

## 11. 下一步

1. 阶段 E：远程访问（优先 VPN，不要把 445 端口暴露到公网）、凭据与备份策略。
2. 可选：按需设置 `SHARE_QUOTA_GB`（当前 0 = 显示真实卷，仅显示层，不是硬限额）；评估是否需要 nmbd/NetBIOS 浏览；在方便时做一次整机重启验证（unc0ver 重启后需要重新越狱）。

---

## 12. 开发环境备忘

- 代码编辑可以在 Windows 上做，**编译必须在 Linux**：Theos 只支持 Linux / macOS 宿主。
- 工作区 `E:\Projects\EchoDrive` 是 **exFAT**：不支持硬链接、不保留可执行位、大小写不敏感。因此：
  - 从 Windows 拷回 VM 后需要 `chmod +x scripts/*.sh`
  - 所有文本文件必须保持 LF（`.gitattributes` 已强制）
  - 建议后续把仓库放到 NTFS 分区，避免上面的坑
- Theos 的 `make` 依赖 mtime，VMware 共享目录（hgfs）上增量编译不可靠，用 git 同步或 scp 更稳。
---

## 13. 阶段 C 进展

- **C0（2026-12-20）**：下载了 `samba-4.10.18.tar.gz`（sha256 `7dcfc2aa…`）与 `samba-4.11.17.tar.gz`（sha256 `15167da1…`）。两者自带的 waf 2.0.17 在 `waflib/Context.py` 里 `import imp`，而 Ubuntu 26.04 的宿主 Python 3.14.4 已移除 `imp`（3.12 起），所以两个版本都在加载 waf 这一步失败。
- **结论**：换宿主 Python 到 3.10（仍带 `imp` 与 `distutils`，Samba 4.10 发布时正值 Python 3.7/3.8）。目标端不受影响：`--disable-python` 后 iPad 上不需要 Python。
- **C0 第二轮（Python 3.10.22）**：两者 `configure --help` 都通过，waf 原生支持 `--cross-compile` / `--cross-execute`。原生 configure 结果：4.10.18 缺 jansson（可 `--without-json` 关闭）；4.11.17 缺 GnuTLS 3.2（4.11 起对所有配置硬依赖）。
- **选定起点**：4.10.18，参数 `--without-ad-dc --disable-python --without-json`。探针已改为默认带 `--without-json`，可用 `SAMBA_CONFIGURE_ARGS` 覆盖。
- **C0 第三轮**：4.10.18 在 `--without-json` 之后停在 libarchive（仅 smbclient tar 模式需要），可 `--without-libarchive` 关闭。help 确认选项是正向声明：`--with-ads`、`--with-ldap`（默认 yes）、`--enable-gnutls`（默认关），另 `--without-ad-dc`、`--disable-python` 可用。
- **C0 第四轮**：4.10.18 随后停在 ACL，提示可用 `--without-acl-support`。help 的完整选项表还确认 `--without-systemd`、`--without-gettext`、`--without-ldb-lmdb` 可用，一并关闭（这些在 iOS 上也用不到）。
- **当前默认 configure 参数**：`--without-ad-dc --disable-python --without-json --without-libarchive --without-acl-support --without-systemd --without-gettext --without-ldb-lmdb`
- **C0 第五轮**：4.10.18 接着停在 LDAP（`--without-ldap`）。LDAP/ADS/winbind/PAM 都属于域功能，独立文件服务用不到，一并加入默认关闭列表；`--without-ntvfs-fileserver` 与 `--without-lttng` 在 help 中有明确声明。
- **C0 第六轮**：configure 停在 `setreuid`/`setresuid`/`seteuid`/`setuidx` 全部 `not found`。根因不是库缺失，而是 GCC 15 默认 C23：Samba 4.10 的测试代码（`source3/lib/util_sec.c` 的 K&R 风格 `main()`）编译不过，其中 `USE_SETUIDX` 是 `mandatory=True`，于是 configure 失败。探针改为导出 `CFLAGS=-Wno-error=implicit-int -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types`，只放宽这几个诊断，不改 `-std`。
- **C0 结论（2026-12-20）**：**4.10.18 原生 configure 通过**（宿主 Python 3.10.22，上述参数，外加 `CFLAGS="-Wno-error=implicit-int -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types"` 以适配 GCC 15）。4.11.17 需 GnuTLS 3.2，放弃。
- **C1 准备**：Theos 实际参数（`make messages=yes`）为 `-target arm64-apple-ios12.0 -isysroot $THEOS/sdks/iPhoneOS16.5.sdk -arch arm64 -resource-dir $THEOS/toolchain/linux/iphone/lib/swift/clang`，链接由 toolchain 自带 `ld` 完成。talloc 独立 configure **不接受** Samba 的 `--cross-compile`/`--cross-answers`（定义在根 wscript），所以改为在根目录做 cross configure，使用独立构建树 `samba-4.10.18-ios`，再只构建 talloc 目标。新增 `scripts/samba-flags.sh`（共享参数）与 `scripts/samba-cross-probe.sh`。
- **C1 第一次 cross configure**：编译器包装器产出 Mach-O 成功；configure 里测试程序编译/链接通过，但执行 arm64 测试程序时报 `Exec format error`，答案文件为空。根因是 Samba bug 13846（waf 2.0.17 丢弃 cross-args，且 prefork 路径绕过被替换的 Popen）。采用社区 workaround：`WAF_NO_PREFORK=1` + 重定义 `test_exec` 的补丁（`smb/patches/samba-4.10.18-0001-test_exec-exec_args.patch`，基于上游附件 15424 重新生成），探针会自动应用。
- **C1 workaround 生效**：答案文件开始写入（5 条 UNKNOWN）。uname 的 4 项是 `define_ret` 检查，要填真实字符串；按真机值填为 `"Darwin"` / `"iPad4,1"` / `"18.7.0"` / 内核版本串，`Checking simple C program: OK`。模板存于 `smb/cross-answers-4.10.18-ios.txt`，探针在答案文件不存在时自动复制。
- **C1 第二轮 answers**：configure 过完头文件检查后卡在大文件支持。`CHECK_LARGEFILE` 先跑 `getconf LFS_CFLAGS`，失败再探测无标志 `off_t` 是否 ≥8 字节。iOS 上没有 `getconf`，而 arm64 的 `off_t` 本来就是 8 字节，所以模板补上 `Checking getconf LFS_CFLAGS: NO`、`Checking for large file support without additional flags: OK`（两个 `-D` 替代方案也标 OK）。
- **C1 第三轮 answers**：补 6 条 `lib/replace` 行为测试：`strtoll`/`strptime`/`C99 vsnprintf`/`HAVE_SHARED_MMAP`/`HAVE_SECURE_MKSTEMP` 为 OK，`HAVE_INCOHERENT_MMAP` 为 NO（Darwin 的 mmap 与 write 一致）。依据为 Apple Libc 源码：`strtol` 无转换置 EINVAL、`strptime` 计算 wday/yday、vfprintf 支持位置参数。
- **C1 第四轮 answers**：补 17 条：iface 用 `getifaddrs`（AIX/IFCONF 不适用）；`NSIG` 为 `"32"`（XNU `__DARWIN_NSIG`）；lmdb 64 位检查 OK（`sizeof(size_t)==8`）；BSD statfs `f_iosize` OK；iconv 非法序列返回 `EILSEQ` OK；Linux 专有的 change notify / oplocks / share modes 为 NO；4 个 iconv 字符集转换 OK；`setreuid`/`seteuid` OK，`setresuid` NO（Darwin 未声明）。
- **C1 第五轮 answers**：补 6 条：`fcntl` 锁 OK（Darwin 支持 64 位锁范围；缺它 configure summary 会报 `No locking available`）、`time_t` 最大值 OK（`gmtime(67768036191676799)` 边界）、`realpath(path, NULL)` OK、`ftruncate` 扩展 OK、`getcwd(NULL,0)` OK（Apple Libc 会自动分配）、`clnt_create()` OK。
- **下一步**：用模板覆盖答案文件后重跑 `samba-cross-probe.sh`。
- **C1 宿主工具**：`use_hostcc` 在 Samba 4.10 已失效（samba-technical 2019-10 确认），`asn1_compile`/`compile_et` 会被编成 arm64。采用嵌入式厂商的 workaround：在原生 x86_64 树里构建这两个工具，交叉 configure 加 `--bundled-libraries='!asn1_compile,!compile_et'` 并把它们放进 PATH。新增 `scripts/samba-host-tools.sh`。原生构建还需修一处 glibc 2.35+ 冲突：`lib/replace/replace.c` 里 `memset_explicit(dest, destsz, ch, count)` 多了一个参数（C23 签名为 `(void *, int, size_t)`），脚本会就地修正。
- **C1 结果（2026-12-20）**：交叉 configure 成功（1m27s），`waf build --targets=talloc` 成功，产出 `bin/default/lib/talloc/libtalloc.dylib`，`Mach-O 64-bit arm64 dynamically linked shared library`。
- **下一步**：构建 `smbd,nmbd`，然后 C2（传入 iPad、最小 smb.conf、SMB2 测试）。
- **C1 完成（2026-12-20）**：`waf build --targets=smbd/smbd,nmbd` 成功（2008 个任务，约 19 秒），产出 `bin/smbd`（137 KB）与 `bin/nmbd`（349 KB），均为 `Mach-O 64-bit arm64 executable`。构建需要 `LDFLAGS="-framework CoreFoundation"`（`charset_macosxfs.c` 引用 CF* 符号；macOS 宿主构建由 root wscript 自动加，Linux 交叉构建要手动给），已加入 `samba-cross-probe.sh`。新增 `scripts/samba-build.sh`。
- **打包发现**：`otool -L bin/smbd` 显示 150 个 dylib 的 install name 全是构建树绝对路径（`/home/starry/samba-probe/...`），且没有 LC_RPATH。C2 必须先用 `install_name_tool` 改成 `@rpath/@loader_path`，再用 ldid 对可执行文件和所有 dylib 签名。
- **下一步（C2）**：打包（install name + 签名）、传到 iPad、最小 smb.conf 与 smbpasswd，然后 SMB2 连接测试。
- **C2 打包原型已验证（2026-12-20）**：4 个可执行文件（`smbd`、`nmbd`、`smbpasswd`、`pdbedit`）加 98 个 dylib 的依赖闭包；install name 全部改写为 `@loader_path/../lib`（二进制）与 `@loader_path`（dylib），`ldid -S` 全部签名，无残留构建树路径；tarball `echodrive-samba-4.10.18-ios.tar.gz` 约 7.5 MB。脚本：`scripts/samba-package-ios.sh`。
- **当前阻塞**：VM 到 iPad `192.168.137.240:22` 可达，但 VM 上没有 SSH 密钥，`ssh -o BatchMode=yes mobile@...` 被拒（publickey,password）；需要 iPad 的 SSH 口令（或先放公钥）才能部署。`testparm` 目标未构建（`pdbedit`/`smbpasswd` 已构建，可用于创建 Samba 用户）。
- **运行环境提醒**：VM 中没有装 `openssh-server`；本轮是通过 VMware `vmrun` guest 操作通道以 `starry` 身份执行命令、用 `copyFileFromGuestToHost` 取日志的。
- **C2 完成（2026-12-20）**：SMB 服务已在 iPad 真机跑通。
  - 部署布局：可执行文件和 98 个 dylib 放在 `/usr/local/samba/{bin,lib}`；数据目录 `/var/mobile/Media/EchoDrive/.system/samba/{private,lock,state,cache,log,run,ncalrpc}`；共享目录 `/var/mobile/Media/EchoDrive/Public`；配置 `/var/mobile/Media/EchoDrive/.system/samba/smb.conf`（模板见 `config/samba/smb.conf`）。
  - **关键发现**：iOS 12 沙盒会阻止从 `/var/...` 对可执行文件做 mmap（`dyld: ... file system sandbox blocked mmap()`）；必须把 bin/lib 放到 `/usr/local/samba`（rootfs 可写）才能加载。`/usr/lib`、`/Library/TweakInject` 等也能加载，`/var` 下的路径不行。
  - Samba 用户：`mobile`（uid 501），passdb 在 private 目录；`smbpasswd -s -c <conf> -a mobile` 创建。密码不写入仓库。
  - 启动：由 EchoDrive Daemon 托管（`echodrive --daemon`，见 §14）；阶段 C 时曾手工用 `/usr/local/samba/bin/smbd -D -s ...` 启动。
  - 验证结果：Windows `net use \\192.168.137.240\Public /user:mobile <密码>` 成功；协商 **SMB3_11**、NTLMv2；写入/读取/建目录/删除均成功，文件属主 `mobile:mobile`；`server min protocol = SMB2_02`、`guest ok = no`、`map to guest = never`、`restrict anonymous = 2`；`interfaces = en0` + `bind interfaces only = yes` 仅监听 Wi-Fi。
  - 备注：强制 `server max protocol = SMB2` 时 Windows 11 的 negotiate 被 Samba 4.10 拒绝（INVALID_PARAMETER，SMB3.1.1 negotiate 上下文兼容性问题）；默认配置 SMB3_11 正常。另在 VM 里用 impacket 做了 SMB2 专项验证：`preferredDialect=SMB2_DIALECT_002`(0x202) 与 `SMB2_DIALECT_21`(0x210) 均能登录并列出 Public，SMB2.1 下 putFile/getFile/deleteFile 成功。smbd 现由 EchoDrive Daemon 托管（见 §14）。`testparm` 目标未构建。
- **C2 重新部署步骤**：`scp build/echodrive-samba-4.10.18-ios.tar.gz root@192.168.137.240:/tmp/` → `tar xzf` → 把 `ios-package/{bin,lib}` 放到 `/usr/local/samba/` → 上传 `config/samba/smb.conf` → `smbpasswd -s -c <conf> -a mobile`（交互式）→ 用 `./scripts/deploy-daemon.sh` 安装 EchoDrive Daemon 与 `com.echodrive.daemon`（见 §14）。
- **开机自启（LaunchDaemon）**：阶段 C 曾用 `com.echodrive.smbd` 直接托管 smbd；阶段 D 起改为 `com.echodrive.daemon`（`echodrive --daemon`），由 daemon 启动并看门狗 smbd，旧的 `com.echodrive.smbd` 已卸载并从仓库删除。详见 §14。过程中确认：launchd 直接拉起的进程已是 session leader，普通 `smbd -F` 会在 `become_daemon()` 的 `setsid()` 失败（`Failed to create session, error code 1`），因此 daemon 启动 smbd 时使用 `--no-process-group`。
- **自启验证**：`launchctl list` 显示 `com.echodrive.daemon`；杀 smbd、杀 daemon、SIGHUP 均按 §14 的预期恢复。未做整机重启（unc0ver 半越狱重启后需重新越狱）；未改动 Koishi 的 `com.zia.daemon`。
- **修改 SMB 口令**（仅影响 Samba，不影响 SSH/系统登录口令）：`/usr/local/samba/bin/smbpasswd -c /var/mobile/Media/EchoDrive/.system/samba/smb.conf mobile`（root 下提示输入新口令两次，无需旧口令）；非交互 `printf 'pw\npw\n' | /usr/local/samba/bin/smbpasswd -s -c <conf> mobile`；可用 `pdbedit -s <conf> -L` 查看用户。口令存于 `private/passdb.tdb`（NTLM 哈希），与 `/etc/master.passwd` 无关。
  - 注意：改口令**不会**使已建立的 SMB 会话失效（旧会话仍是已认证状态）。如需立即踢掉旧会话，在 iPad 上 `killall smbd`（约 5 秒后 EchoDrive Daemon 重新拉起），然后让客户端重连。
  - 匿名/guest 测试（impacket 新会话）：匿名 SMB2 会话建立成功（Samba 默认行为），但访问 Public 返回 `STATUS_ACCESS_DENIED`；`guest` 空口令登录被拒（`STATUS_LOGON_FAILURE`）。Windows 资源管理器不弹口令通常是因为已有 `net use` 会话被复用，并非匿名访问。
- **共享容量显示（dfree command，2026-12-20）**：
  - 默认 `SHARE_QUOTA_GB=0` 报告 iPad 真实 APFS 卷：当前总量 124,999,956 KB（约 119.2 GiB）、可用约 113,312,364 KB（约 108.1 GiB）；Windows 的“已用”= 总量 - 可用，包含 iOS/其他 App 的占用。
  - 把 `/var/mobile/Media/EchoDrive/.system/samba/quota.conf` 里的 `SHARE_QUOTA_GB` 设为非 0 值（GiB）后，Public 会显示为固定容量，已用 = `du -sk Public`，可用 = 容量 - 已用；脚本 `config/samba/echodrive-dfree`，`smb.conf` 的 `[Public]` 增加了 `dfree command` 与 `dfree cache time = 30`。改 `quota.conf` 不需要重启 smbd（最长缓存 30 秒）；改 `smb.conf` 才需要重启。实测 `SHARE_QUOTA_GB=64` 输出 `67108864 67104656 1024`（已用 4208 KB）。
  - 这是**显示层**的容量/占用，不是硬限额；实际写入仍受 iPad APFS 卷剩余空间限制。Samba 的 `max disk size` 只截断报告值、不反映共享目录占用，本方案未使用它。
- **iOS 兼容补丁 0006**：`source3/wscript` 用 `sys.platform`（Linux 构建宿主）判断目标 OS，把 iOS 目标误定义为 `LINUX`，导致 `sysquotas_linux.c` 等 Linux 专属代码被编入。补丁在交叉编译时用编译器预定义宏探测目标 OS（Apple → `darwin`）。另外默认参数新增 `--without-quotas`、`--without-sendfile-support`，进一步隔离宿主机差异。
- **iOS 兼容补丁 0004/0005**：`source3/wscript` 在交叉构建时跳过 `yp_get_default_domain` 检测（clang 隐式声明会让它误判，进而误定义 `HAVE_NETGROUP`，`access.c`、`source3/lib/util.c` 的 NIS/YP 代码因此编不过）；`source3/lib/util.c` 的 `smb_panic_s3()` 里另一个 `system()` 也按 fault.c 的方式在 iOS 上整块编掉。补丁 0004/0005 已入库。
- **iOS 兼容补丁 0003**：`lib/util/access.c` 在 `HAVE_NETGROUP` 下调用 `yp_get_default_domain()`，但 iOS SDK 没有 `rpcsvc/ypclnt.h`/YP 客户端 API（configure 的 `CHECK_FUNCS_IN` 放过了隐式声明，误置 `HAVE_NETGROUP`）。补丁在 iOS 目标上将该调用改为 `mydomain = NULL`，保留 `innetgr()`。补丁文件 `smb/patches/samba-4.10.18-0003-ios-no-yp-client.patch`。
- **iOS 兼容补丁 0002**：`smbd` 编译到 `lib/util/fault.c` 时 `system()` 被 iOS SDK 标为 unavailable；该调用只用于可选的 panic action，已用 `smb/patches/samba-4.10.18-0002-ios-no-panic-system.patch` 在 iOS 目标上整块编掉（macOS 不受影响）。
- **目标名**：`waf list` 里 smbd 的最终目标叫 `smbd/smbd`（不是 `smbd`），nmbd 叫 `nmbd`；构建命令用 `--targets=smbd/smbd,nmbd`。
---

## 14. 阶段 D：EchoDrive Daemon（看门狗与开机自启）

阶段 D 让 EchoDrive 自己的守护进程托管 Samba，并由 launchd 在开机时启动这个守护进程。

### 结构

- 可执行文件：`/usr/local/bin/echodrive`（`echodrive --daemon`）。`echodrive-systest` 保留为 Phase A/B 的原名；两者由同一套源码在 `Makefile` 中构建。
- LaunchDaemon：`/Library/LaunchDaemons/com.echodrive.daemon.plist`（模板 `config/launchd/com.echodrive.daemon.plist`），`RunAtLoad` + `KeepAlive` + `ThrottleInterval 10`，运行：
  `echodrive --daemon --smbd /usr/local/samba/bin/smbd --smb-conf /var/mobile/Media/EchoDrive/.system/samba/smb.conf`
- daemon 作为父进程启动 `smbd -F --no-process-group -s <conf>`，监督其退出并在 5 秒后重启（`--restart-delay` 可调）；SIGTERM/SIGINT 停止 smbd 并退出；SIGHUP 重启 smbd（改完 smb.conf 后可用 `kill -HUP <daemon-pid>`）。
- 启动/退出时会用 `/usr/bin/killall smbd` 清理遗留的 smbd。
- 旧的 `com.echodrive.smbd` LaunchDaemon（直接托管 smbd）已卸载并从仓库删除。

### 两个必须注意的进程组细节

1. launchd 直接拉起 `smbd -F` 时，进程已经是 session leader，`become_daemon()` 的 `setsid()` 会失败（`Failed to create session, error code 1`）。所以 daemon 启动 smbd 时带 `--no-process-group`（Samba 4.10 传入 `no_session`，跳过 setsid）。
2. Samba 的 smbd 父进程退出时会执行 `kill(0, SIGTERM)`（`source3/smbd/server.c:155`）。如果 smbd 和 daemon 共用进程组，daemon 会被一起杀掉。daemon 在 fork 后、exec smbd 前调用 `setpgid(0,0)`，让 smbd 拥有独立进程组（`ps` 的 PGID 是 smbd 自己的 PID）。

### 日志

- `/var/log/echodrive-daemon.err.log`（launchd StandardErrorPath；`ed_log` 的 INFO/WARN）
- `/var/log/echodrive-daemon.out.log`
- Samba 自身日志仍在 `/var/mobile/Media/EchoDrive/.system/samba/log/smbd.log`

### 部署

```bash
IPAD_HOST=192.168.137.240 ./scripts/deploy-daemon.sh
```

脚本会上传 `/usr/local/bin/echodrive` 与 LaunchDaemon plist，卸载旧的 `com.echodrive.smbd`，清理 smbd 并加载 `com.echodrive.daemon`。

### 2026-12-20 真机验证

- `launchctl list` 显示 `com.echodrive.daemon` 运行；`ps` 显示 `echodrive --daemon` 和一组 `smbd -F --no-process-group`。
- 对 smbd 主进程发 SIGTERM：daemon 存活，日志 `restarting smbd in 5 second(s)`，约 5 秒后新的 smbd 启动。
- `killall smbd`：同样只重启 smbd，daemon 不受影响（进程组隔离生效）。
- 杀 daemon（SIGTERM）：日志 `stopping/stopped`，launchd KeepAlive 立即重启 daemon 并再次拉起 smbd。
- `kill -HUP <daemon>`：立即重启 smbd（`SIGHUP received; restarting smbd`）。
- 445 端口正常；impacket 匿名 SMB2.1 会话建立成功、访问 Public 仍被拒绝；`com.echodrive.smbd` 已不在 launchd 列表中。
- 未做整机重启：这台 iPad 使用 unc0ver 半越狱，重启后需要重新越狱；LaunchDaemon 的 RunAtLoad/KeepAlive 已配置，重新越狱后由 launchd 加载。

---

## 15. 许可与 Samba 源代码

- EchoDrive 自身代码采用 MIT 许可（见 `LICENSE`）。
- `smb/patches/` 是对 Samba 4.10.18 的修改，按 Samba 的 GPLv3 授权；Samba 源码不随本仓库分发，构建脚本从 https://download.samba.org/pub/samba/stable/ 获取对应版本并应用这些补丁。
- 本仓库不包含 Samba 二进制；发布说明中也不附带预编译包。
