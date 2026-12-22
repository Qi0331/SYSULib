# 校园图书馆系统

本目录是 Qt 6/C++ 桌面端工程，包含 `LibraryServer`、`LibraryClient` 和 `LibraryAdmin` 三个 CMake 目标。网页端位于同仓库的 `LibraryWeb`，所有端共用同一个服务端与 MySQL 数据库。

## 获取代码

```powershell
git clone https://github.com/Qi0331/SoftwareExercise1.git
cd SoftwareExercise1\LibraryCpp
git pull --ff-only origin main
```

## Windows 开发环境

推荐安装 Qt 6 Desktop Kit，并将 Qt SDK 安装到 `D:\Qt`。同时安装 Qt Creator、CMake 和 Ninja。项目需要 Qt 6 Widgets、Network、Sql，以及 MySQL 8 客户端和 QMYSQL 驱动。

在 Qt Creator 中打开本目录的 `CMakeLists.txt`，选择 Qt 6 Desktop Kit 后构建即可。项目提供了 `CMakePresets.json`，使用 Qt 6.12.1、MinGW 15.1 和 Ninja 时可以直接复用 `qt6121-mingw64` 配置。命令行构建示例：

```powershell
cmake --preset qt6121-mingw64
cmake --build --preset qt6121-mingw64-release
```

如果不使用预设，也可以手动指定构建目录：

```powershell
cmake -S D:\path\to\SoftwareExercise1\LibraryCpp `
  -B D:\QtBuild\CampusLibrary-Fresh `
  -G Ninja `
  -DCMAKE_PREFIX_PATH=D:\Qt\6.x.x\mingw_64
cmake --build D:\QtBuild\CampusLibrary-Fresh
```

请按本机实际 Qt 版本调整路径。源码和构建目录建议放在 D 盘。

## 运行顺序

1. 启动 MySQL 8 服务。
2. 设置数据库环境变量。

```powershell
$env:DB_USER = "root"
$env:DB_PASSWORD = "你的MySQL密码"
```

3. 首次初始化数据库。

```powershell
D:\QtBuild\CampusLibrary-Fresh\LibraryServer.exe --init
```

4. 可选地导入演示书目。

```powershell
D:\QtBuild\CampusLibrary-Fresh\LibraryServer.exe --seed
```

5. 在 Qt Creator 中点击绿色运行按钮时，默认启动 `LibraryClient`，登录页标题应为“中大图书馆 · 登录”。这是读者端。
6. 保持 `LibraryServer.exe` 运行，再启动 `LibraryClient.exe` 或 `LibraryAdmin.exe`。`LibraryServer` 是后台服务，不会弹出登录窗口。管理端登录页标题为“中大图书馆 · 管理端登录”。

项目已在 CMake 中将 `LibraryClient` 标记为 Qt Creator 的默认可运行目标，避免绿色运行按钮误启动管理端。

如果更换了构建目录，必须把 Qt 运行库部署到 exe 所在目录，否则 Windows 可能加载其他 Qt 版本并报“无法定位程序输入点”。Qt 6.12.1 的部署命令如下：

```powershell
D:\Qt\6.12.1\mingw_64\bin\windeployqt.exe --release --compiler-runtime --no-translations D:\QtBuild\CampusLibrary-Fresh\LibraryClient.exe
```

`Start-Library.cmd` 适合已有打包运行目录的情况。纯源码构建时，建议从 Qt Creator 或构建目录启动。

## 当前 Qt 功能

- 馆员注销/恢复书目确认弹窗
- 注销书目排到列表末尾并显示灰色状态
- 借阅成功和预约成功弹窗提示
- 到书预约按钮显示为“借阅”
- 按热度、书名、作者和个人偏好排序
- 读者本地书单/收藏，主页顶部显示收藏书目并支持确认借阅
- `assets/campus/img01.jpg` 至 `img10.jpg` 已加入 Qt 资源系统

## 数据库与端口

- MySQL：`3306`
- Qt 客户端到服务端：TCP `8765`
- 网页服务：HTTP `8766`

## 给协作 Agent 的部署要点

1. 执行 `git clone` 或 `git pull --ff-only origin main`。
2. 只把 `LibraryCpp/CMakeLists.txt` 作为 Qt CMake 项目打开。
3. 使用 Qt 6 Desktop Kit，不使用 Qt 5 Kit。
4. 确认 `assets/campus` 目录存在，CMake 会自动打包校园图片资源。
5. 先启动服务端，再启动读者端或馆员端。
6. 不要提交 `build`、Qt 安装目录、数据库密码或本机生成的运行文件。

完整测试流程见 [使用说明-测试版.md](使用说明-测试版.md)。
