# Razer Blade 16 (2023) · OpenCore EFI

[中文](#中文) · [English](#english) · [Component sources / 组件来源](THIRD_PARTY.md)

## 中文

这份配置来自一台能启动 macOS 26.7.1 的 2023 款 Razer Blade 16，配备 Core i9-13950HX、RTX 4090 Laptop（10de:2757）、AUO 内屏（06af:8ea6）、AX211 和 ELAN0406 触控板。已于 2026-12-02 从当前内置 EFI 重新提取并核对，公开配置与 2026-10-22 的启动基线一致。其他 GPU、屏幕和 Blade 型号需要独立适配。

### 生成安装 U 盘的 EFI

1. 在 macOS 上准备 Python 3.9 或更高版本、macOS 安装 U 盘和当前可启动 EFI 的独立备份。首次装机需要其他 macOS 环境来生成 EFI。下载仓库或克隆后在其根目录打开终端。
2. 先执行 `shasum -a 256 -c SHA256SUMS`，再执行 `python3 prepare.py`。脚本按锁定版本从上游下载文件，同时核对归档和单文件的 SHA-256。然后用 macserial 为本机生成独立的 MacBookPro16,2 身份，运行与引导程序配套的 ocvalidate。全程使用普通账号。
3. 将生成的 **build/Blade16/EFI** 文件夹复制到一个**空的、用于本次测试的 U 盘 EFI 系统分区**根目录，确认 `EFI/BOOT/BOOTx64.efi`、`EFI/OC/OpenCore.efi` 和 `EFI/OC/config.plist` 均存在。已有 Windows、其他系统引导或救援 EFI 的分区应另行保留。通过固件的一次性启动菜单选择这支 U 盘。
4. OpenCore 出现后选择 macOS 安装器或现有 macOS。确认这台机器实际启动、输入和存储设备正常后再考虑迁移到内置 EFI。保留能启动的 U 盘和私有身份。**build/** 中有新生成的序列号、MLB、ROM 与 UUID，应保存在本地。
5. GPU、音频系统驱动和 HeliPort 需要另外安装。公开脚本始终按 components.json 重建上述已启动基线。下表右栏记录原机后续采用的私有升级配置，本机恢复镜像保存在机主本地。参见[第三方组件](THIRD_PARTY.md)与[安装后组件](post-install/README.md)。

### 驱动版本 / Driver versions

机型 / Hardware: Razer Blade 16 (2023), i9-13950HX, RTX 4090 Laptop, AUO 06AF:8EA6, Intel AX211, ELAN0406. macOS Tahoe 26.7.1 (25G241). 核对日期 / Audit: 2026-12-02.

左栏记录升级前该次启动实际加载的内核扩展，以及已启动配置对应的 EFI 文件和系统组件。右栏记录本机升级与私有重装包选用的文件和开关。新版显卡和蓝牙的真机结果要在下一次启动后验证。**Booted baseline** identifies the pre-upgrade boot and its companion files. **Kit target** identifies the files selected for the original machine and its private reinstall kit. GPU and Bluetooth operation on the target build awaits a hardware reboot test.

**公开构建和原机部署 / Public build and deployment.** `prepare.py` 构建清单锁定的公开 EFI 基线。原机的内置 EFI 已写入新版 OpenCore、Lilu、VoodooI2C 和蓝牙配置并读回核对。系统盘的辅助内核集合（AuxKC）已读回四项 3.1 GPU 扩展和 3.6.9d5 音频扩展。配套 GSP 620.70.06 固件和适配 3.1 的亮度控制器也已写入。当前会话仍在运行升级前的 2.5.2，GPU 加速、120 Hz、背光、关屏唤亮和蓝牙要等下一次真机启动后验收。

`prepare.py` reproduces the pinned public EFI baseline. On the original machine, the updated OpenCore, Lilu, VoodooI2C and Bluetooth EFI files were written and verified on disk. The auxiliary kernel collection on the system disk was verified to contain all four GPU extensions at 3.1 and the 3.6.9d5 audio extension. Matching GSP 620.70.06 firmware and the brightness controller adapted for 3.1 were installed. The running session still uses the 2.5.2 GPU driver from the pre-upgrade boot. GPU acceleration, 120 Hz, brightness, display blank/wake and Bluetooth on the upgraded combination require a subsequent hardware boot test.

| 组件 / Component | 已启动基线 / Booted baseline | 重装目标 / Kit target | 版本来源及说明 / Provenance and status |
|---|---|---|---|
| BOOTx64, OpenCore, OpenRuntime, ResetNvramEntry | 1.0.9 DEBUG `963025f` | 1.0.9 DEBUG `0b92019` | 同版本号的更新开发构建 / New development build. Latest tagged release **1.0.8**. [Build](https://github.com/acidanthera/OpenCorePkg/commit/0b920192ee4133f18f64cb73766044a9e8c42b8f) · [Stable](https://github.com/acidanthera/OpenCorePkg/releases/tag/1.0.8) |
| OpenCanopy | 1.0.8 DEBUG | 1.0.9 DEBUG `0b92019` | 与 OpenCore 同一构建 / Same package as OpenCore. |
| HfsPlus, apfs_aligned, OpenCanopy resources | OcBinaryData `32500d5` | 相同 / Same | 59 个使用的上游文件与核对日 HEAD 逐项吻合 / All 59 referenced upstream files match the current tree. [Tree](https://github.com/acidanthera/OcBinaryData/tree/640e7e9240938f2529e725351e1e1150dc3569db) |
| NullMothSafe.efi | v1.14.1 helper | 相同 / Same | 两个菜单项共用一份 EFI 工具；v3.1 源码树无同名工具 / Two picker entries share this helper. [Source](https://github.com/nullmoth/nvidia-macos-driver/tree/v1.14.1/app/Resources) |
| Lilu | 1.7.3 `0515f40` | 1.7.3 `0249c3a` | 开发构建 / Development snapshot, tagged **1.7.2**. [Build](https://github.com/acidanthera/Lilu/commit/0249c3a918c68a43891350f35fded615b1575776) |
| VirtualSMC, SMCBatteryManager | 1.3.9 `b5c62c2` | 相同 / Same | 开发构建 / Development, tagged **1.3.8**. SMCLightSensor, SMCProcessor, SMCSuperIO **1.3.9** remain disabled. [Upstream](https://github.com/acidanthera/VirtualSMC) |
| NVMeFix; RestrictEvents | 1.1.4 `4862220`; 1.1.7 `9265e78` | 相同 / Same | 开发构建 / Development, corresponding tags **1.1.3**, **1.1.6**. [NVMeFix](https://github.com/acidanthera/NVMeFix) · [RestrictEvents](https://github.com/acidanthera/RestrictEvents) |
| CpuTopologyRebuild; ECEnabler | 2.0.2; 1.0.6 `29dcde7` | 相同 / Same | 版本号与各自正式版一致 / Match their released version numbers. [CPU](https://github.com/b00t0x/CpuTopologyRebuild/releases/tag/2.0.2) · [EC](https://github.com/averycblack/ECEnabler/releases/tag/1.0.6) |
| VoodooI2C, VoodooI2CHID, VoodooI2CServices, VoodooGPIO, VoodooInput | 2.9.1 / 1 / 1 / 1.1 / 1.1.7, I²C build `5c0c99c` | 同版本号，I²C build `3e30404` | 保留 8086:7A4C 的 133 MHz 控制器配置 / Retains the 133 MHz controller personality. I²C tag **2.9.1**. [Build](https://github.com/VoodooI2C/VoodooI2C/commit/3e30404d201626a322660dd13e6902805035ea2c) |
| USBToolBox; UTBMap; XHCI-unsupported | 1.2.0; 1.1; 0.9.2 | 相同 / Same | UTBMap 为本机端口表，后两项为纯 plist。UTBDefault **1.0** 随包保留，未注入 / Machine port map and codeless matches. UTBDefault is unlisted. [USBToolBox](https://github.com/USBToolBox/kext/releases/tag/1.2.0) |
| AMFIPass; WhateverGreen | 1.4.1; 1.7.2 `093e76f` | 相同 / Same | AMFIPass follows the OCLP pin. WhateverGreen development build, tagged **1.7.1**. [OCLP](https://github.com/dortania/OpenCore-Legacy-Patcher) · [WhateverGreen](https://github.com/acidanthera/WhateverGreen) |
| itlwm (AX211); HeliPort | 2.3.0 `51543d6`; 1.5.0 | 相同 / Same | DexterSLamb 分支及 HeliPort 正式版 / Fork build and stable companion. Network presets are cleared from the kit. [Wi‑Fi](https://github.com/DexterSLamb/itlwm/commit/51543d6cfecf8aae3f66792b0699f5a1bb16a368) · [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases/tag/v1.5.0) |
| IntelBTPatcher; IntelBluetoothFirmware (8087:0033) | 2.5.0 `a414375`, off | **2.5.3**, on | lshbluesky 分支正式版，包含对应产品号固件 / Fork release. OpenIntelWireless official tag **2.4.0**. Pairing needs a boot test. [Fork](https://github.com/lshbluesky/IntelBluetoothFirmware/releases/tag/v2.5.3) · [Upstream](https://github.com/OpenIntelWireless/IntelBluetoothFirmware/releases/tag/v2.4.0) |
| BlueToolFixup | 2.7.3 `6538902`, off | 2.7.3 `6538902`, on | 配合 Intel 蓝牙启用 / Enabled with Intel Bluetooth. Development, tagged **2.7.2**. [BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM) |
| NVRM; NVAccel; NVRMFB; NVRMAGDC | 全部 / All **2.5.2** | 全部 / All **3.1** | NullMoth 社区发行版。NVRMFB 另含本机 AUO 8 位 AUX 背光适配。macOS 26 uses the packaged Tahoe NVAccel build. [3.1 release](https://github.com/nullmoth/nvidia-macos-driver/releases/tag/v3.1) |
| NVMTLDriver; Nouveau/NVK; Vulkan loader | 2.5.2 release set | 3.1 release set | NVMTL bundle version 为 **0.1**，可执行文件 SHA-256 前缀 `aa16ed89e19c` → `f11b3a1c522c`。NVK prefix `a3a6451e7a1` → `90913f3c71a`. Vulkan loader remains **1.4.362** (same bytes). The older NVIDIAShared and air-opt are retired. [3.1 source](https://github.com/nullmoth/nvidia-macos-driver/tree/v3.1) |
| NVIDIA GSP firmware: ga10x, tu10x | 615.78.08 | **620.70.06** | 两份固件均随驱动配套 / Both images are pinned to the matching NVIDIA release. [NVIDIA](https://github.com/NVIDIA/open-gpu-kernel-modules/tree/620.70.06) |
| BladeAUXNative; BrightnessKeys | 1.0.0 on; 1.0.4 off | 1.0.0 on; 1.0.4 off | 本机原生亮度桥接 / Local AUO bridge. BrightnessKeys development snapshot `37bdf47`, tagged **1.0.3**. [BrightnessKeys](https://github.com/acidanthera/BrightnessKeys) |
| VoodooHDA-SOF; Intel audio DSP | **3.6.9d5**; firmware **2.2.0** | 相同 / Same | 本机适配，已用数字内麦实测收音 / Board-specific build; acoustic input verified on the baseline. Upstream VoodooHDA stable **3.6.8**, **3.7.1-alpha** preview. RPL-S signed firmware and 48 kHz topology are embedded. [SOF fork](https://github.com/new-green/VoodooHDA-SOF) · [Firmware](https://github.com/thesofproject/sof-bin/tree/fcd5ae85ead7ecd67ff199335b61fac825843ca0/v2.2.x/sof-v2.2/intel-signed) |
| Sinetek-rtsx | 9.0.0 off | 相同 / Same | SD 读卡驱动未启用 / SD reader disabled. [Release](https://github.com/cholonam/Sinetek-rtsx/releases/tag/Releases/v9.0) |
| 10 项 ACPI SSDT / ten ACPI tables | 当前主板配置 / board-specific AML | 相同 / Same | 保留触控板、EC、合盖和 USB 配置 / Includes EC, GPIO, USB and lid tables. No separate upstream version for this board configuration. |
| Intel A788 iGPU | 未启用 / inactive | 未启用 / inactive | 另备 WhateverXe **0.8.7** 和 Graphics **0.4.6** 供核显测试 / Separate optional test files. The target EFI keeps the display on the RTX. [WhateverXe](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.7) · [Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6) |

Dortania 的 RELEASE/DEBUG 标记表示编译模式。上表将源项目正式标签与开发快照分别列出。Dortania’s RELEASE/DEBUG labels describe the build configuration. Development commit identifiers identify same-version rebuilds. [Dortania build index](https://github.com/dortania/build-repo/blob/builds/latest.json)

### 实测状态

| 功能 | 记录 |
|---|---|
| 启动与图形选择器 | 真机曾用基线启动。按字节核对到 OpenCore 1.0.9 开发调试版（963025f）与 OpenCanopy 1.0.8。图形选择器设为 External，使用上游 GoldenGate 图标和默认背景。仓库重建产物通过静态校验，尚未独立完成一次全新安装。 |
| 显示 | RTX 4090 Laptop 曾在 3840 × 2400、120 Hz 下运行。AUX 硬件亮度、亮度键、完全熄屏与键鼠唤亮曾在配套软件上通过真机测试。后来的 EFI 调整一度导致仅滑块变化。完整透明、动画流畅度和 HDR 需在各台机器实测。 |
| 睡眠 | 已观察到误判合盖、黑屏及整机唤醒失败。历史关屏验收测的是内屏。此 EFI 不负责设置 macOS 的睡眠策略。 |
| 音频 | 内置扬声器和音量键已实测。VoodooHDA 3.6.9d5 启动 Intel 数字麦克风后，CoreAudio 默认输入选为 Internal Microphone，两个测试频率均通过收音验证。 |
| 网络与输入 | AX211 通过 itlwm 与 HeliPort 曾成功联网，ELAN0406 曾能移动、点击和拖拽。公开基线关闭 Intel 蓝牙扩展，原机新版 EFI 已启用 Intel 固件和两项配套扩展。AirDrop、Apple Watch 解锁和蓝牙功能均需另外验证。 |

原快照启动时启用了放宽 AMFI 与 SIP 的设置，本机此前移除 AMFI 参数后曾无法启动。请先核查配置并保留恢复介质。麦克风权限使用 macOS「系统设置 → 隐私与安全性 → 麦克风」管理。

## English

This EFI is based on the internal EFI re-extracted on 2026-12-02 from a 2023 Razer Blade 16 running macOS 26.7.1. Its publishable configuration and boot components match the October 22, 2026 baseline. The machine has a Core i9-13950HX, RTX 4090 Laptop (10de:2757), AUO panel (06af:8ea6), AX211 and ELAN0406 trackpad. Other panel, GPU and Blade variants require independent validation.

### Prepare the installer USB

1. On macOS, have Python 3.9 or later, a macOS installer USB and a separate backup of your working EFI. A first-time installation needs access to another macOS environment for the build. Open a terminal in the downloaded or cloned project.
2. Run `shasum -a 256 -c SHA256SUMS`, then `python3 prepare.py` as your ordinary user. The builder retrieves pinned upstream artifacts, verifies both archive and member hashes, generates a unique MacBookPro16,2 identity with macserial and validates the personalized configuration with the bootloader's matching ocvalidate.
3. Copy **build/Blade16/EFI** to the root of an **empty EFI system partition on a spare installer USB**. Verify the presence of `EFI/BOOT/BOOTx64.efi`, `EFI/OC/OpenCore.efi` and `EFI/OC/config.plist`. Keep existing Windows, other OS or recovery bootloaders on their original partition. Choose the test USB through the firmware's one-time boot menu.
4. Select the macOS installer or an existing macOS system in OpenCore. Validate boot, storage and input on your own machine before migrating anything to its internal disk. Keep the working USB as a recovery path. The serial, MLB, ROM and UUID under **build/** belong to your private installation.
5. Install the GPU and audio system drivers and HeliPort separately. This repository rebuilds the EFI. The bilingual table above identifies the recorded boot and the separate upgrade target. The personal restore disk image is kept locally. See [component sources](THIRD_PARTY.md) and [post-install components](post-install/README.md).

### Hardware validation

| Feature | Evidence |
|---|---|
| Boot and picker | The baseline booted on the original laptop. Its bootloader matches the OpenCore 1.0.9 development DEBUG build at 963025f, with OpenCanopy 1.0.8. The External picker uses GoldenGate resources and the default background. The rebuilt configuration passed static validation. A fresh OS installation from this public build awaits a hardware boot test. |
| Display | The RTX 4090 Laptop ran the panel at 3840 × 2400 and 120 Hz. Hardware AUX brightness, brightness keys, full panel blanking and input wake worked with the matching services in earlier tests. After later EFI changes the brightness indicator sometimes moved without a physical change. HDR, animation pacing and full transparency need testing on the destination system. |
| Sleep | False lid events, black screens and full-system wake failures occurred. Earlier successful blank/wake tests covered display power. macOS sleep policy must be managed separately. |
| Audio | The speakers and volume keys work. With the machine-specific VoodooHDA 3.6.9d5 build, Intel SOF started and CoreAudio selected Internal Microphone. The built-in array captured both acoustic test tones. |
| Networking and input | AX211 with itlwm and HeliPort connected to Wi-Fi. ELAN0406 previously worked for pointer movement, clicks and drag. The public baseline disables Intel Bluetooth kexts. The updated private EFI enables the Intel firmware and its two companion kexts. Bluetooth, AirDrop and Apple Watch unlock remain unverified. |

The baseline relaxes AMFI and SIP. Removing the AMFI boot flags previously prevented this system from starting. Review the configuration and keep bootable recovery media handy. Manage microphone access through macOS System Settings → Privacy & Security → Microphone.
