# 中大图书馆管理系统（SYSULib）

中山大学校园图书馆多端管理系统，包含 **Qt 读者桌面端**、**Qt 馆员管理端**、**Web 读者端**、**手机 H5 读者端** 与 **统一 C++/Qt 服务端（MySQL 8）**，五端实时共享同一数据库。

---

## 方式一：免编译最快体验（推荐，2 分钟跑齐 100% 功能）

> 无需安装 Qt / MinGW / CMake，只需本机有 **MySQL 8** 和 **MySQL Connector/ODBC 8.0（64 位 Unicode 驱动）**。

1. 在右侧 **Releases** 下载最新版 `SYSULib-v1.1.0-win64.zip` 并解压到任意英文路径（例如 `D:\SYSULib`）。
2. 双击 **`Start-Library.cmd`**，输入你本机的 MySQL `root` 密码：
   - 首次运行会自动建库建表、生成初始账号（`admin`、`reader1`、`reader2`、`reader3`）并**在终端打印密码，请保存**（若忘记密码，可随时双击 `Reset-Login.cmd` 重置）；
   - 自动补齐约 2,000 条仿真历史借阅与 1 条逾期演示记录，供热力图、流通率和滞纳金提醒验收；
   - 看到 `LibraryServer ready, TCP 8765 HTTP 8766` 及局域网 IP 后保持该窗口打开。
3. 按需直接双击启动各端：
   - **Qt 读者端**：双击 `bin\LibraryClient.exe`（用 `reader1` 登录；另一台电脑无需装 Qt/MySQL，只需在登录框「服务器地址」填写主机局域网 IP 即可跨机联机）
   - **Qt 馆员端**：双击 `bin\LibraryAdmin.exe`（用 `admin` 登录；同样支持跨机填主机 IP 联机；可用根目录 `sample_books_import.csv` 直接测试批量导入）
   - **Web 读者端**：双击 `Serve-Web.cmd`，浏览器打开 `http://127.0.0.1:8899/index.html`（点右上角「连接服务器」登录）
   - **手机读者端**（手机与电脑连同一手机热点/局域网）：无需额外脚本，直接在手机浏览器打开服务端终端打印的 `http://<电脑IP>:8766` 即可使用（如需 HTTPS 8443 也可双击 `Start-Mobile.cmd`）

---

## 方式二：源码编译运行（Qt Creator）

1. 克隆仓库：
   ```powershell
   git clone https://github.com/Qi0331/SYSULib.git
   ```
2. 用 **Qt Creator（Qt 6 MinGW 64-bit Kit）** 打开 `LibraryCpp/CMakeLists.txt` 并构建。
3. 在 **项目 → 运行设置 → `LibraryServer` → 环境** 中添加本机环境变量（切勿写入源码）：
   - `DB_USER=root`
   - `DB_PASSWORD=<你的MySQL密码>`
   - *(首次空库在 Command line arguments 临时填 `--init` 运行一次建表，记下初始账号密码后清空)*
4. 先启动 `LibraryServer`，看到 `LibraryServer ready, TCP 8765 HTTP 8766` 后，再切换运行 `LibraryClient` 或 `LibraryAdmin`。

---

## 核心功能亮点

- **全端统一视觉**：中大深绿（`#103e36` / `#116953`）+ 暖金（`#e2bf79`）宽屏设计，接入官方透明底校徽与怀士堂/图书馆/校训校园素材。
- **核心流通业务**：馆藏多条件检索、借阅、续借（精确区分逾期/次数上限/他人预约）、归还、预约排队自动分配馆藏册、实时滞纳金计算与罚金结清。
- **多端数据同步**：书单收藏入库（`favorites` 表）全端同步、封面与简介入库（`book_media` 表）、登录失败 5 次锁定 60 秒限流、操作审计日志（`audit_log`）。
- **馆员分析与批处理**：GitHub 风格星期×时段借阅热力图、馆藏流通率与冷门下架建议、综合热度榜（`借阅×3 + 收藏×2 + 搜索/查看×1`）、读者热搜词与零结果缺书采编建议、馆员代借/预约排队管理/复本状态维护、CSV 批量导入（逐行预览校验与单事务原子提交）及全量借阅/逾期名单 CSV 导出。
- **高可用与实时同步**：Qt 端异步非阻塞网络请求、状态栏连接指示灯、断线指数退避自动重连，以及基于服务端增量 `version` 的全端自动实时刷新；服务端 `/api/health` 实时探测 MySQL 并支持自动重连。

## 目录结构

```text
├── LibraryCpp/          # Qt 6 / C++ 服务端、读者端、管理端与手机 H5 网关
│   ├── common/          # 异步网络客户端、断线重连组件、CSV 编解码工具
│   ├── ui/              # 借阅热力图等自绘组件
│   ├── assets/campus/   # 校园实景与透明校徽/水印资源
│   ├── mobile/          # 手机 H5 读者端与 HTTPS 网关
│   ├── schema.sql       # MySQL 数据库建表脚本
│   └── CMakeLists.txt   # CMake 工程入口
├── LibraryWeb/          # Web 读者端（含 150+ 图书封面与校园视觉样式）
└── sample_books_import.csv  # 批量导入 CSV 测试样例
```
