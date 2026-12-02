# Backlight and speaker routing · 背光与扬声器路由

**中文**　EFI 中的 BladeAUXNative 只提供与 macOS 的内核桥接。硬件亮度和键鼠唤亮还依赖匹配的用户态控制器、正确的 NullMoth 2.5.2 驱动以及已有的睡眠策略。系统的音量条或亮度条发生变化时，应在真机上同时确认实际扬声器响度或内屏亮度。

在已安装匹配驱动的系统上，可从本目录以普通用户依次运行以下两条命令。第一条核对四个系统驱动，第二条只读核对驱动、模式和电源注册表状态。任一项失败时，应保留原有系统服务。这个公开版本没有为未知系统提供一键系统级安装。若使用基线机器上已有的服务，可核对其控制器与 `payload/aux-controller-615` 的 SHA-256。请勿在其他驱动版本上跳过哈希检查。

**English**　The EFI bridge requires the matching user-space backlight controller, NullMoth 2.5.2 system drivers and appropriate macOS sleep policy. On an existing matching installation, run the following read-only checks as your own user from this directory. The first verifies the four driver bundles. The second checks the display and power registry. Preserve the installed services if either check fails. This release provides the locally used controller, audio routing payloads and their source for inspection. Installing these services on a new OS image still requires machine-specific validation. Test the actual panel and speakers as well as their on-screen controls.

```sh
shasum -a 256 -c payload/expected-gpu-2.5.2.sha256
./payload/aux-controller-615 --registry-check
```

`build-controller.command` recompiles the user-space AUX controller with Apple's command line tools and compares it with the recorded payload. The source of the audio-routing tool is in `source/audio-output-normal.c`. The custom ACPI lid table and its source are in the EFI template and `acpi-source/`.
