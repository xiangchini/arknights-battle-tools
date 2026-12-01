# Arknights Battle Tools

《明日方舟》Windows 战斗调试面板｜点选敌人或干员，实时查看血量、调整属性、在地图上移动单位，还能逐格自定义干员攻击范围。基于 Mr-Courage 的 IL2CPP 模板扩展。

项目使用 C++17 和 Dear ImGui，面向 Windows x64 IL2CPP 客户端。项目与游戏官方无关。[上游项目](https://github.com/Mr-Courage/il2cpp-mod-template)

- 标记敌人和我方干员，显示敌人实时生命值，点击单位查看战斗属性。
- 编辑生命值、防御和法抗，输入坐标或选点移动单位，将敌人切换为友方。
- 修改我方干员的基础攻击力和阻挡数，逐格编辑当前模式的攻击范围，并可恢复修改前的范围。

## 构建与测试

需要 Windows 和 x64 MinGW-w64（GCC、G++、Windows 头文件及库）。将工具链的 `bin` 加入 `PATH`，或将环境变量 `MINGW` 指向工具链根目录。Dear ImGui 1.91.0 的构建所需源码随仓库提供。

在仓库根目录执行以下命令。

```powershell
.\build.cmd          # 构建 DLL
.\build.cmd -Clean   # 清理并重新构建
.\build.cmd -Test    # 构建 DLL 并运行攻击范围测试
```

编译产物位于根目录的 `il2cpp_mod.dll`。测试可脱离游戏运行，覆盖攻击范围的坐标解析、去重、数量和坐标边界。

## 使用与目录

DLL 需要在兼容的宿主中加载。加载后按 **Insert** 打开「敌人绘制」面板。模块和程序集名称在 `src/mod_config.h` 中配置，可选运行时配置见 `config/mod.ini.example`。不同客户端版本的运行时类型和方法可能有变化，战斗功能需在对应版本实测。[功能说明](docs/enemy-overlay.md)

| 目录 | 内容 |
| --- | --- |
| `src/` | 战斗面板、单位编辑与范围编辑 |
| `il2cpp_core/` | IL2CPP 运行时访问封装 |
| `third_party/` | Dear ImGui 源码及许可 |
| `config/` | 配置示例 |
| `tests/` | 攻击范围输入测试 |
| `docs/` | 面板与攻击范围使用说明 |

Git 仓库保留可构建源码。游戏转储、游戏资产、外部加载工具和本地产物留在 Git 跟踪范围之外。

项目沿用上游模板的 MIT 许可，Dear ImGui 也使用 MIT 许可，原作者声明随源码保留。[项目许可证](LICENSE) · [Dear ImGui 许可证](third_party/imgui/imgui-1.91.0/LICENSE.txt)
