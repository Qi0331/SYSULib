# 校园图书馆 · Web 版界面

仿照北京城市图书馆官网（https://bjlib.clcn.net.cn/）的设计语言重做的一版前端界面，
用于软件工程实训期末大作业的界面演示。后端功能沿用 `../LibraryCpp` 的既有设计，暂未接服务器。

## 运行

不依赖任何构建工具，两种方式任选：

```bash
# 1. 直接双击 index.html（file:// 打开也可，localStorage 正常）
# 2. 起一个静态服务器（推荐，路径与相对链接更稳）
python -m http.server 8899
# 浏览器打开 http://127.0.0.1:8899/index.html
```

## 页面

| 文件 | 页面 | 主要功能 |
|---|---|---|
| `index.html` | 首页 | 视觉 banner、检索胶囊、公告、图书馆数据、图书推荐 |
| `search.html` | 馆藏检索 | 字段检索、分类/在架筛选、排序、分页 |
| `book.html?id=1` | 书目详情 | 元数据、馆藏册状态、借阅/预约 |
| `my.html` | 我的借阅 | 读者卡、当前借阅、续借、归还、预约、历史 |
| `admin.html` | 馆员工作台 | KPI 概览、图书管理、借还管理、读者管理 |

借阅、归还、续借、预约都会写入 `localStorage`，刷新不丢，可在页面上真实演示整套流程。
演示数据在 `assets/js/data.js`，字段与 `LibraryCpp/schema.sql` 的
`books / copies / loans / holds / rules` 对齐。

## 目录

```
LibraryWeb/
├── index.html
├── search.html
├── book.html
├── my.html
├── admin.html
└── assets/
    ├── css/
    │   ├── base.css      # 设计 token、导航、banner、按钮、页脚、响应式
    │   └── pages.css     # 各页面布局：首页/检索/详情/我的/后台
    └── js/
        ├── api.js        # 与 C++ 服务端（127.0.0.1:8766）通信
        ├── data.js       # 演示数据（12 种书、24 册、3 位读者）
        └── app.js        # 渲染与借还逻辑（离线/在线双模式）
```

## 设计 token

配色与版式按「Apple 布局语言（大留白、克制配色、柔和阴影）+ 中大朱红米白」实现，
标题用宋体衬线、正文用系统无衬线：

```css
--red:      #B72D22   主色，只用于主按钮、当前导航与强调
--red-hover:#DC5947   主按钮 hover
--ink:      #1B262F   深墨：页面头、读者卡、侧栏
--topbar:   #343A40   顶部导航
--bg:       #FAF8F4   页面底色（米白）
--text:     #333333   标题 / 正文主色
--text-2:   #6B6259   次要文字
--text-3:   #999999   辅助文字
--line:     #E6E1D8   线条与分隔
--gold:     #C7A779   金棕点缀
--serif:    "Songti SC", "STSong", "宋体", SimSun, "Times New Roman", serif
--sans:     -apple-system, "PingFang SC", "Microsoft YaHei", sans-serif
```

圆角：卡片 16px、按钮与标签胶囊 980px、输入框 12px。

关键尺寸：导航 72px、首页 banner 高度 `clamp(430px, 46vw, 552px)`、
检索胶囊 660×62、二级信息条 52px、内容左右留白 `clamp(20px, 4.6vw, 76px)`。
断点 1280 / 1024 / 860 / 480；860 以下导航收进汉堡抽屉，检索分面折叠为「筛选与排序」。

## 与 C++ 服务端对接（已实现）

`LibraryCpp/server.cpp` 在原有 TCP 8765 之外，新增了一个极简 HTTP 层 **8766**，
复用同一套 `execute()` 与数据库事务，浏览器可以直接调用：

```
POST http://127.0.0.1:8766/api     body: {"op":"login","name":"reader1","password":"..."}
GET  http://127.0.0.1:8766/api/health
```

支持的操作沿用原协议：`login / view / borrow / reserve / return / renew / cancel`。
响应为 JSON，带 `Access-Control-Allow-Origin: *`，因此前端可以跑在任意静态服务器上。

### 启动

1. 先关掉原来那个 `LibraryServer` 窗口（8765 端口要被新服务端接管）；
2. 双击 `LibraryCpp\Start-Web.cmd`，输入 MySQL root 密码；
   脚本会把带 HTTP 的服务端部署到打包目录、写入演示书目（`--seed`）、再启动服务；
3. 打开 `LibraryWeb/index.html`，点右上角 **连接服务器**，用 `reader1` 登录
   （密码是首次 `--init` 时打印的随机串；忘了可以删库重跑 `Start-Library.cmd`）。

### 前端行为

- 未登录 = **演示模式**，数据来自 `data.js`，借还写 `localStorage`；
- 登录后 = **在线模式**，所有列表与借还都走服务端，和 C++ 客户端看到的是同一份数据；
- `api.js` 里的地址可用 `localStorage['campus-api-base']` 覆盖。

### 编译

`server.cpp` 只多了标准库与 QtCore/Network/Sql 的用法，没有引入新依赖。
正常用 Qt Creator 或 `cmake --build` 即可；本机验证时用的是：

```bash
g++ -std=c++17 -O2 -DQT_NO_DEBUG \
  -I <qt>/include/qt6 -I <qt>/include/qt6/QtCore \
  -I <qt>/include/qt6/QtNetwork -I <qt>/include/qt6/QtSql \
  server.cpp -o build-http/LibraryServer.exe \
  -L <qt>/lib -lQt6Core -lQt6Network -lQt6Sql
```

注意：`build-http` 里的这份是按上面命令编的，**没有内嵌 schema 资源**，所以
`--init` 仍请用原版 `Start-Library.cmd`；`--seed` 与正常启动不受影响。

## 版权说明

本项目的**布局、配色、字号、间距**参考了北京城市图书馆官网的公开设计，
但未使用对方的任何图片、logo、字体文件或代码；banner 为纯 CSS 几何拼贴，
封面为 CSS 渐变占位块，全部为自建素材。仅用于课程学习。
