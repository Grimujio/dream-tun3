# 当前状态

- **状态**：`[DONE]` `MENU-BARRACKS-APK`：候选包 Windows 客户端（`tunshi_game.exe`）、`content/`（1,457 份文件）与 Android 安装包（`吞食天地3v1.6.0.apk`）已全部同步更新为最新代码与资源，并完成远端推送。
- **本批核心变更**：
  - 菜单「道具」改为「军营」，原队伍拆分为现队伍（8 席：4 出战 + 4 替补）与军营（不获经验，仍计入最高等级强化解锁与铁匠铺候选）；队伍与军营均使用状态栏大头像与原版花纹弹窗。
  - 战斗经验：出战存活者 100% `resultShare`，现队伍替补席按本场实际出战总人数算基准并拿 80%（防送死刷经验、兼容多周目 `storyFormation`）；单次连升合并提示一次「等级提升 +N」（原版 `rewardDigits` 瓦片数字）。
  - 物品栏中间格筛选前为 5 分类筛选栏（`全部 / 消耗 / 武器 / 防具 / 道具`），进入下方列表后展示物品属性；剧情道具保留独立底层存储并在「道具」分类只读展示。
  - 美术精修：关羽头像改为 24 位真彩青玉绿，并修复关羽、孔明、张飞、黄忠 4 人头像的蓝/青眼像素。
- **验收**：全量 CTest 27/28（仅 2 个既有无关 Python `resource_tools` 测试失败）；`check_format`、`check_md_remnants`、`check_rule_dependencies`、`resource_build.py validate/compile`、`tunshi_windows_checks.exe launch` 全部通过；Android `assembleRelease` 双 ABI（`arm64-v8a`、`armeabi-v7a`）与 1,457 份内置资源 SHA-256 逐文件一致（173,671,557 字节）。未连接设备，未验证安卓真机安装或启动。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交。
