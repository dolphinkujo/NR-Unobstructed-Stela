# NR Unobstructed Stela

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Version](https://img.shields.io/badge/Version-0.0.2-green.svg)](https://github.com/dolphinkujo/NR-Unobstructed-Stela/releases)

《艾尔登法环：黑夜君临》（*Elden Ring: Nightreign*）无赖（Raider）绝招「图腾石碑」（Totem Stela / `AEG302_000`）防挡路与半透明优化插件，基于 Mod Engine 3（ME3）原生 x64 Hook DLL 实现，**零资产文件替换**，兼容各类参数/贴图 Mod。

A native Mod Engine 3 (ME3) x64 DLL mod for *Elden Ring: Nightreign* that makes friendly Raider's **Totem Stela** (`AEG302_000`) unobstructed for allies while keeping wall-jumping, top-deck standing, and enemy blocking intact—with zero asset file edits.

> [!CAUTION]
> **仅限离线模式及 Seamless Co-op 无缝联机使用**，严禁用于官方联机或尝试绕过反作弊（EAC）。
> **Offline mode and Seamless Co-op ONLY.** Do not use on official online servers or attempt to bypass EAC.

---

## 核心特性 / Features

仅作用于**友方无赖**召唤的图腾石碑；敌对无赖（如夜之无赖、天秤镜像无赖等）召唤的石碑完整保留原版实体与外观。

Applies **only** to Totem Stelas summoned by **friendly Raiders** (hostile Raiders keep vanilla solid collision and visuals):

1. **友方地面无缝穿碑 + 保留外侧蹬墙跳（Seamless Side Pass-Through & Wall-Jump）**
   - 玩家、联机队友（含濒死倒地队友）与友方召唤物（如复仇者灵体）在地面步行、冲刺、翻滚及折返时，可无延迟、无阻力穿过石碑任意侧面。
   - 在石碑外侧起跳滞空时自动恢复外侧碰撞，可正常蹬墙跳登上碑顶；石碑内部起跳不会卡模。
2. **碑顶双向承重（2-Way Solid Top Slab）**
   - 站在石碑顶部稳固不掉落（主动跳下或走离边缘除外）。
   - 从石碑内部向上起跳仍会撞击顶板底面，无法直接穿顶。
3. **友方全攻击无阻碍穿透 + 敌方完整阻挡（Friendly Attack Pass-Through, Enemies Blocked）**
   - 友方全部弹道（法术、祷告、战技子弹、弓箭、投掷物）直接穿透友方石碑，无撞墙爆炸、无插箭、无碰撞火花与音效。
   - 友方近战不弹刀（绕过 `isAttackBacklash`），且允许隔碑命中后方敌人（绕过 `isDamageCover`）。
   - 敌人移动、近战与远程弹道均维持原版阻挡。
4. **镜头与锁定防遮挡（Camera & Lock-on Penetration）**
   - 镜头穿过友方石碑不拉近贴脸；锁定视线（Lock-on LOS）不被友方石碑打断。
5. **运行时半透明渲染（Runtime Semi-Transparency）**
   - 纯内存控制石碑透明度，不修改任何 `.geombnd` / 贴图资源；本地玩家进入石碑内部时自动进一步淡化，地面与碑顶视角透明度一致。
   - 支持 `.ini` 配置文件热重载（修改后约 1 秒生效，无需重启游戏）。

---

## 安装与使用 / Installation & Usage

### 方式一：直接解压发行包（推荐）

1. 安装 [Mod Engine 3 (ME3)](https://github.com/garyttierney/me3)。
2. 从 [Releases](https://github.com/dolphinkujo/NR-Unobstructed-Stela/releases) 下载 `NR-Unobstructed-Stela-v0.0.2.zip` 并解压到**纯英文路径**目录。
3. 双击 `launch_unobstructed_stela.bat` 即可启动游戏（或手动执行）：
   ```powershell
   me3 launch -g nightreign -p nr_unobstructed_stela.me3 --disable-arxan true
   ```

### 方式二：集成到现有 ME3 配置

将 `nr_unobstructed_stela.dll`（及可选的 `nr_unobstructed_stela.ini`）复制到现有 `.me3` 配置所在目录，在 `.me3` 文件中确保开启 `disable_arxan = true` 并添加：

```toml
[[natives]]
path = "nr_unobstructed_stela.dll"
```

---

## 配置说明 / Configuration (`nr_unobstructed_stela.ini`)

首次运行若同目录无 `.ini` 将自动生成默认配置；默认 `auto_reload = true`，编辑保存后约 1 秒自动生效：

| 分区 | 配置项 | 默认值 | 说明 |
| --- | --- | --- | --- |
| `[general]` | `enabled` | `true` | 总开关 |
| `[general]` | `auto_reload` | `true` | 配置文件热重载（约 1 秒检测） |
| `[physics]` | `side_pass_through` | `true` | 友方地面无缝穿过侧面 |
| `[physics]` | `airborne_outside_wall_jump` | `true` | 外侧起跳保留墙面碰撞以支持蹬墙跳 |
| `[physics]` | `top_two_way_solid` | `true` | 碑顶双向承重（顶面可站立、内部起跳顶头） |
| `[physics]` | `top_normal_threshold` | `0.70` | 顶板法线 `|normal.y|` 判定阈值 |
| `[physics]` | `top_min_height` | `2.20` | 顶板相对石碑底部的最低判定高度（米） |
| `[physics]` | `outside_plane_margin` | `0.15` | 空中外侧墙面判定容差（米） |
| `[physics]` | `wall_jump_min_air_time` | `0.02` | 触发外侧蹬墙跳实体的最小滞空时间（秒） |
| `[combat]` | `friendly_bullet_pass_through` | `true` | 友方法术/祷告/战技/弓箭/投掷物无特效穿透 |
| `[combat]` | `friendly_melee_no_backlash` | `true` | 友方近战不弹刀 |
| `[combat]` | `friendly_melee_ignore_cover` | `true` | 友方近战可隔碑命中敌人 |
| `[camera]` | `ignore_camera_collision` | `true` | 镜头穿透友方石碑不拉近 |
| `[camera]` | `ignore_lock_on_los` | `true` | 锁定视线穿透友方石碑 |
| `[visual]` | `semi_transparent` | `true` | 友方石碑运行时半透明 |
| `[visual]` | `normal_alpha` | `0.40` | 默认不透明度（`0.05` ~ `1.00`） |
| `[visual]` | `inside_alpha` | `0.16` | 角色进入石碑内部时的不透明度 |
| `[visual]` | `inside_radius` | `2.35` | 触发内部淡化的水平半径（米） |
| `[visual]` | `inside_height` | `2.40` | 触发内部淡化的高度上限（米，需低于碑顶约 `5.0m`） |
| `[debug]` | `log_enabled` / `verbose_log` | `true` / `false` | 诊断日志开关（`nr_unobstructed_stela.log`） |

---

## 从源码构建 / Build from Source

依赖：
- **MSVC（推荐，CI 默认）**：Visual Studio 2022（x64 Native Tools Command Prompt）
- **Zig（备选）**：[Zig](https://ziglang.org/) `0.13.0+`
- [MinHook](https://github.com/TsudaKageyu/minhook) 源码（放入 `refs/minhook/` 或通过 `-MinHookDir` 指定）

使用 MSVC 编译 DLL（在 VS x64 开发者命令行中执行）：
```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_msvc.ps1
```

使用 Zig 编译 DLL：
```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_dll.ps1
```

打包发行压缩包（输出至 `release/NR-Unobstructed-Stela-v0.0.2.zip`）：
```powershell
powershell -ExecutionPolicy Bypass -File .\tools\package_release.ps1 -Version 0.0.2 -SkipBuild
```

---

## License

MIT License — see [LICENSE](LICENSE).
