# Razer Blade 16 (2023) · OpenCore EFI

[中文](#中文) · [English](#english) · [Component sources / 组件来源](THIRD_PARTY.md)

## 中文

这份配置来自一台能启动 macOS 26.7.1 的 2023 款 Razer Blade 16，配备 Core i9-13950HX、RTX 4090 Laptop（10de:2757）、AUO 内屏（06af:8ea6）、AX211 和 ELAN0406 触控板。已于 2026-12-02 从当前内置 EFI 重新提取并核对，公开配置与 2026-10-22 的启动基线一致。其他 GPU、屏幕和 Blade 型号需要独立适配。

### 生成安装 U 盘的 EFI

1. 在 macOS 上准备 Python 3.9 或更高版本、macOS 安装 U 盘和当前可启动 EFI 的独立备份。首次装机需要其他 macOS 环境来生成 EFI。下载仓库或克隆后在其根目录打开终端。
2. 先执行 `shasum -a 256 -c SHA256SUMS`，再执行 `python3 prepare.py`。脚本按锁定版本从上游下载文件，同时核对归档和单文件的 SHA-256。然后用 macserial 为本机生成独立的 MacBookPro16,2 身份，运行与引导程序配套的 ocvalidate。全程使用普通账号。
3. 将生成的 **build/Blade16/EFI** 文件夹复制到一个**空的、用于本次测试的 U 盘 EFI 系统分区**根目录，确认 `EFI/BOOT/BOOTx64.efi`、`EFI/OC/OpenCore.efi` 和 `EFI/OC/config.plist` 均存在。已有 Windows、其他系统引导或救援 EFI 的分区应另行保留。通过固件的一次性启动菜单选择这支 U 盘。
4. OpenCore 出现后选择 macOS 安装器或现有 macOS。确认这台机器实际启动、输入和存储设备正常后再考虑迁移到内置 EFI。保留能启动的 U 盘和私有身份。**build/** 中有新生成的序列号、MLB、ROM 与 UUID，应保存在本地。
5. GPU 系统驱动、音频驱动和 HeliPort 需要另外准备。已启动基线使用 NullMoth 2.5.2、VoodooHDA 3.6.8 和 HeliPort。NullMoth 3.1 尚未安装或在这套配置上验收，2.5.2 背光程序只接受原有驱动哈希。上游 2.5.2 标签可访问，本次未验证有可直接安装的系统驱动二进制包。参见 [第三方组件](THIRD_PARTY.md) 和 [安装后组件](post-install/README.md)。

### 实测状态

| 功能 | 记录 |
|---|---|
| 启动与图形选择器 | 真机曾用基线启动。按字节核对到 OpenCore 1.0.9 开发调试版（963025f）与 OpenCanopy 1.0.8。图形选择器设为 External，使用上游 GoldenGate 图标和默认背景。仓库重建产物通过静态校验，尚未独立完成一次全新安装。 |
| 显示 | RTX 4090 Laptop 曾在 3840 × 2400、120 Hz 下运行。AUX 硬件亮度、亮度键、完全熄屏与键鼠唤亮曾在配套软件上通过真机测试。后来的 EFI 调整一度导致仅滑块变化。完整透明、动画流畅度和 HDR 需在各台机器实测。 |
| 睡眠 | 已观察到误判合盖、黑屏及整机唤醒失败。历史关屏验收测的是内屏。此 EFI 不负责设置 macOS 的睡眠策略。 |
| 音频 | VoodooHDA 内置扬声器与音量键曾实测出声，重装或改变 EFI 后需要复测。内置麦克风目前没有实测到输入电平。枚举出来的右侧麦克风接口属于组合插孔，物理插孔录音尚未验收。 |
| 网络与输入 | AX211 通过 itlwm 与 HeliPort 曾成功联网，ELAN0406 曾能移动、点击和拖拽。快照里 Intel 蓝牙 kext 已关闭。AirDrop、Apple Watch 解锁和蓝牙功能均需另外验证。 |

原快照启动时启用了放宽 AMFI 与 SIP 的设置，本机此前移除 AMFI 参数后曾无法启动。请先核查配置并保留恢复介质。麦克风权限使用 macOS「系统设置 → 隐私与安全性 → 麦克风」管理。

## English

This EFI is based on the internal EFI re-extracted on 2026-12-02 from a 2023 Razer Blade 16 running macOS 26.7.1. Its publishable configuration and boot components match the October 22, 2026 baseline. The machine has a Core i9-13950HX, RTX 4090 Laptop (10de:2757), AUO panel (06af:8ea6), AX211 and ELAN0406 trackpad. Other panel, GPU and Blade variants require independent validation.

### Prepare the installer USB

1. On macOS, have Python 3.9 or later, a macOS installer USB and a separate backup of your working EFI. A first-time installation needs access to another macOS environment for the build. Open a terminal in the downloaded or cloned project.
2. Run `shasum -a 256 -c SHA256SUMS`, then `python3 prepare.py` as your ordinary user. The builder retrieves pinned upstream artifacts, verifies both archive and member hashes, generates a unique MacBookPro16,2 identity with macserial and validates the personalized configuration with the bootloader's matching ocvalidate.
3. Copy **build/Blade16/EFI** to the root of an **empty EFI system partition on a spare installer USB**. Verify the presence of `EFI/BOOT/BOOTx64.efi`, `EFI/OC/OpenCore.efi` and `EFI/OC/config.plist`. Keep existing Windows, other OS or recovery bootloaders on their original partition. Choose the test USB through the firmware's one-time boot menu.
4. Select the macOS installer or an existing macOS system in OpenCore. Validate boot, storage and input on your own machine before migrating anything to its internal disk. Keep the working USB as a recovery path. The serial, MLB, ROM and UUID under **build/** belong to your private installation.
5. Prepare the GPU and audio system drivers and HeliPort separately. The recorded boot used NullMoth 2.5.2, VoodooHDA 3.6.8 and HeliPort. NullMoth 3.1 has not been installed or validated for this release. The optional 2.5.2 backlight controller requires the original driver hashes. The 2.5.2 source tag is available. A downloadable prebuilt 2.5.2 system-driver installer has not been verified. See [component sources](THIRD_PARTY.md) and [post-install components](post-install/README.md).

### Hardware validation

| Feature | Evidence |
|---|---|
| Boot and picker | The baseline booted on the original laptop. Its bootloader matches the OpenCore 1.0.9 development DEBUG build at 963025f, with OpenCanopy 1.0.8. The External picker uses GoldenGate resources and the default background. The rebuilt configuration passed static validation. A fresh OS installation from this public build awaits a hardware boot test. |
| Display | The RTX 4090 Laptop ran the panel at 3840 × 2400 and 120 Hz. Hardware AUX brightness, brightness keys, full panel blanking and input wake worked with the matching services in earlier tests. After later EFI changes the brightness indicator sometimes moved without a physical change. HDR, animation pacing and full transparency need testing on the destination system. |
| Sleep | False lid events, black screens and full-system wake failures occurred. Earlier successful blank/wake tests covered display power. macOS sleep policy must be managed separately. |
| Audio | The built-in speakers and volume keys previously worked with VoodooHDA. They need retesting after reinstalling or changing the EFI. The internal mic currently shows no verified input level. The enumerated right-hand mic endpoint describes a combo jack. Physical jack recording remains untested. |
| Networking and input | AX211 with itlwm and HeliPort connected to Wi-Fi. ELAN0406 previously worked for pointer movement, clicks and drag. The snapshot disables Intel Bluetooth kexts. Bluetooth, AirDrop and Apple Watch unlock remain unverified. |

The baseline relaxes AMFI and SIP. Removing the AMFI boot flags previously prevented this system from starting. Review the configuration and keep bootable recovery media handy. Manage microphone access through macOS System Settings → Privacy & Security → Microphone.
