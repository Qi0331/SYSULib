/* 演示数据：与 LibraryCpp/schema.sql 的 books / copies / loans / holds / rules 对齐 */

const RULES = { maxBooks: 5, days: 30, renewCount: 1, renewDays: 15, holdHours: 48 };

const CATEGORY_TONE = {
  计算机: "cover-cs",
  文学: "cover-lit",
  历史: "cover-hist",
  社科: "cover-soc",
  经济: "cover-eco",
  艺术: "cover-art"
};

const BOOKS = [
  {
    id: 1, isbn: "978-7-04-059125-5", title: "数据库系统概论",
    author: "王珊, 萨师煊", publisher: "高等教育出版社", year: 2023,
    category: "计算机", cls: "TP311.13", cover: "cover-cs",
    summary: "系统讲述数据库系统的基本概念、关系模型、SQL、事务与并发控制，是国内高校数据库课程使用最广的教材。",
    copies: [
      { id: 101, barcode: "C-0001", location: "东校园 A 区 03 架", status: "available" },
      { id: 102, barcode: "C-0002", location: "东校园 A 区 03 架", status: "available" },
      { id: 103, barcode: "C-0003", location: "东校园 A 区 03 架", status: "available" },
      { id: 104, barcode: "C-0004", location: "南校园 基藏书库", status: "available" }
    ]
  },
  {
    id: 2, isbn: "978-7-115-54792-1", title: "C++ Primer 中文版",
    author: "Stanley B. Lippman 等", publisher: "人民邮电出版社", year: 2022,
    category: "计算机", cls: "TP312.8", cover: "cover-cs",
    summary: "C++ 领域的经典入门与进阶读物，覆盖语言核心、标准库与 C++11/14/17 新特性。",
    copies: [
      { id: 201, barcode: "C-0101", location: "东校园 B 区 12 架", status: "available" },
      { id: 202, barcode: "C-0102", location: "东校园 B 区 12 架", status: "available" },
      { id: 203, barcode: "C-0103", location: "东校园 B 区 12 架", status: "available" }
    ]
  },
  {
    id: 3, isbn: "978-7-111-63237-6", title: "深入理解计算机系统",
    author: "Randal E. Bryant", publisher: "机械工业出版社", year: 2022,
    category: "计算机", cls: "TP303", cover: "cover-cs",
    summary: "从程序员视角讲解计算机系统：数据表示、汇编、存储器层次、链接、异常控制流与并发。",
    copies: [
      { id: 301, barcode: "C-0201", location: "东校园 B 区 04 架", status: "available" },
      { id: 302, barcode: "C-0202", location: "东校园 B 区 04 架", status: "available" }
    ]
  },
  {
    id: 4, isbn: "978-7-111-54678-3", title: "算法导论",
    author: "Thomas H. Cormen 等", publisher: "机械工业出版社", year: 2020,
    category: "计算机", cls: "TP301.6", cover: "cover-cs",
    summary: "算法领域的权威教材，系统覆盖排序、图算法、动态规划、NP 完全性等主题。",
    copies: [
      { id: 401, barcode: "C-0301", location: "东校园 B 区 01 架", status: "available" },
      { id: 402, barcode: "C-0302", location: "东校园 B 区 01 架", status: "available" },
      { id: 403, barcode: "C-0303", location: "东校园 B 区 01 架", status: "available" }
    ]
  },
  {
    id: 5, isbn: "978-7-121-37456-7", title: "计算机网络",
    author: "谢希仁", publisher: "电子工业出版社", year: 2021,
    category: "计算机", cls: "TP393", cover: "cover-cs",
    summary: "国内计算机网络课程的经典教材，按五层模型讲解协议、路由、传输与网络安全。",
    copies: [
      { id: 501, barcode: "C-0401", location: "东校园 B 区 09 架", status: "available" },
      { id: 502, barcode: "C-0402", location: "东校园 B 区 09 架", status: "available" },
      { id: 503, barcode: "C-0403", location: "东校园 B 区 09 架", status: "available" }
    ]
  },
  {
    id: 6, isbn: "978-7-111-52369-6", title: "操作系统概念",
    author: "Abraham Silberschatz", publisher: "机械工业出版社", year: 2019,
    category: "计算机", cls: "TP316", cover: "cover-cs",
    summary: "操作系统领域的经典教材，覆盖进程、线程、调度、内存管理、文件系统与虚拟化。",
    copies: [
      { id: 601, barcode: "C-0501", location: "东校园 B 区 06 架", status: "available" },
      { id: 602, barcode: "C-0502", location: "东校园 B 区 06 架", status: "available" }
    ]
  },
  {
    id: 7, isbn: "978-7-5442-9756-1", title: "百年孤独",
    author: "加西亚·马尔克斯", publisher: "南海出版公司", year: 2019,
    category: "文学", cls: "I775.45", cover: "cover-lit",
    summary: "布恩迪亚家族七代人的传奇故事，魔幻现实主义文学的里程碑。",
    copies: [
      { id: 701, barcode: "C-0601", location: "南校园 D 区 05 架", status: "available" },
      { id: 702, barcode: "C-0602", location: "南校园 D 区 05 架", status: "available" },
      { id: 703, barcode: "C-0603", location: "南校园 D 区 05 架", status: "available" }
    ]
  },
  {
    id: 8, isbn: "978-7-5063-9534-6", title: "活着",
    author: "余华", publisher: "作家出版社", year: 2020,
    category: "文学", cls: "I247.57", cover: "cover-lit",
    summary: "以福贵的一生写尽中国近半个世纪的苦难与坚韧，余华最广为人知的长篇。",
    copies: [
      { id: 801, barcode: "C-0701", location: "南校园 D 区 02 架", status: "available" },
      { id: 802, barcode: "C-0702", location: "南校园 D 区 02 架", status: "available" },
      { id: 803, barcode: "C-0703", location: "南校园 D 区 02 架", status: "available" },
      { id: 804, barcode: "C-0704", location: "南校园 D 区 02 架", status: "available" }
    ]
  },
  {
    id: 9, isbn: "978-7-02-000220-7", title: "围城",
    author: "钱钟书", publisher: "人民文学出版社", year: 2018,
    category: "文学", cls: "I246.5", cover: "cover-lit",
    summary: "以方鸿渐的经历为线索，写尽知识分子的困境与婚姻的「围城」隐喻。",
    copies: [
      { id: 901, barcode: "C-0801", location: "南校园 D 区 03 架", status: "available" },
      { id: 902, barcode: "C-0802", location: "南校园 D 区 03 架", status: "available" }
    ]
  },
  {
    id: 10, isbn: "978-7-5302-1668-0", title: "平凡的世界",
    author: "路遥", publisher: "北京十月文艺出版社", year: 2021,
    category: "文学", cls: "I247.57", cover: "cover-lit",
    summary: "以孙少安、孙少平兄弟为中心，描绘改革年代中国城乡社会的巨大变迁。",
    copies: [
      { id: 1001, barcode: "C-0901", location: "南校园 D 区 06 架", status: "available" },
      { id: 1002, barcode: "C-0902", location: "南校园 D 区 06 架", status: "available" },
      { id: 1003, barcode: "C-0903", location: "南校园 D 区 06 架", status: "available" }
    ]
  },
  {
    id: 11, isbn: "978-7-229-03098-2", title: "三体",
    author: "刘慈欣", publisher: "重庆出版社", year: 2020,
    category: "文学", cls: "I247.55", cover: "cover-lit",
    summary: "中国科幻的里程碑，从红岸基地到三体文明，构建了一个宏大而冷酷的宇宙社会学。",
    copies: [
      { id: 1101, barcode: "C-1001", location: "南校园 D 区 08 架", status: "available" },
      { id: 1102, barcode: "C-1002", location: "南校园 D 区 08 架", status: "available" },
      { id: 1103, barcode: "C-1003", location: "南校园 D 区 08 架", status: "available" },
      { id: 1104, barcode: "C-1004", location: "南校园 D 区 08 架", status: "available" }
    ]
  },
  {
    id: 12, isbn: "978-7-5086-7688-2", title: "人类简史：从动物到上帝",
    author: "尤瓦尔·赫拉利", publisher: "中信出版社", year: 2020,
    category: "历史", cls: "K02", cover: "cover-hist",
    summary: "以认知革命、农业革命与科学革命为线索，重新讲述智人如何成为地球的主宰。",
    copies: [
      { id: 1201, barcode: "C-1101", location: "南校园 C 区 02 架", status: "available" },
      { id: 1202, barcode: "C-1102", location: "南校园 C 区 02 架", status: "available" },
      { id: 1203, barcode: "C-1103", location: "南校园 C 区 02 架", status: "available" }
    ]
  },
  {
    id: 13, isbn: "978-7-101-05203-9", title: "万历十五年",
    author: "黄仁宇", publisher: "中华书局", year: 2019,
    category: "历史", cls: "K248.3", cover: "cover-hist",
    summary: "从一个看似平淡的年份切入，剖析明代政治、财政与制度的深层困境。",
    copies: [
      { id: 1301, barcode: "C-1201", location: "南校园 C 区 04 架", status: "available" },
      { id: 1302, barcode: "C-1202", location: "南校园 C 区 04 架", status: "available" }
    ]
  },
  {
    id: 14, isbn: "978-7-108-06375-7", title: "中国历代政治得失",
    author: "钱穆", publisher: "生活·读书·新知三联书店", year: 2018,
    category: "历史", cls: "D691", cover: "cover-hist",
    summary: "以汉、唐、宋、明、清五代为例，讲透中国传统政治制度的演变与得失。",
    copies: [
      { id: 1401, barcode: "C-1301", location: "南校园 C 区 07 架", status: "available" },
      { id: 1402, barcode: "C-1302", location: "南校园 C 区 07 架", status: "available" }
    ]
  },
  {
    id: 15, isbn: "978-7-208-16501-5", title: "乡土中国",
    author: "费孝通", publisher: "上海人民出版社", year: 2020,
    category: "社科", cls: "C912.82", cover: "cover-soc",
    summary: "以差序格局、礼治秩序等概念剖析中国基层社会的结构与运行逻辑。",
    copies: [
      { id: 1501, barcode: "C-1401", location: "南校园 E 区 01 架", status: "available" },
      { id: 1502, barcode: "C-1402", location: "南校园 E 区 01 架", status: "available" }
    ]
  },
  {
    id: 16, isbn: "978-7-300-26555-9", title: "社会学概论新修",
    author: "郑杭生", publisher: "中国人民大学出版社", year: 2019,
    category: "社科", cls: "C91", cover: "cover-soc",
    summary: "系统介绍社会学的基本概念、理论流派与研究方法，是国内高校常用教材。",
    copies: [
      { id: 1601, barcode: "C-1501", location: "南校园 E 区 03 架", status: "available" },
      { id: 1602, barcode: "C-1502", location: "南校园 E 区 03 架", status: "available" }
    ]
  },
  {
    id: 17, isbn: "978-7-208-17133-6", title: "置身事内：中国政府与经济发展",
    author: "兰小欢", publisher: "上海人民出版社", year: 2021,
    category: "社科", cls: "F124", cover: "cover-soc",
    summary: "从地方政府投融资、土地财政与产业政策切入，解释中国经济增长的微观机制。",
    copies: [
      { id: 1701, barcode: "C-1601", location: "南校园 E 区 05 架", status: "available" },
      { id: 1702, barcode: "C-1602", location: "南校园 E 区 05 架", status: "available" },
      { id: 1703, barcode: "C-1603", location: "南校园 E 区 05 架", status: "available" }
    ]
  },
  {
    id: 18, isbn: "978-7-301-25691-2", title: "经济学原理",
    author: "N. 格里高利·曼昆", publisher: "北京大学出版社", year: 2020,
    category: "经济", cls: "F0", cover: "cover-eco",
    summary: "以十大原理开篇，用贴近生活的案例讲清微观与宏观经济学的基本框架。",
    copies: [
      { id: 1801, barcode: "C-1701", location: "南校园 E 区 08 架", status: "available" },
      { id: 1802, barcode: "C-1702", location: "南校园 E 区 08 架", status: "available" },
      { id: 1803, barcode: "C-1703", location: "南校园 E 区 08 架", status: "available" }
    ]
  },
  {
    id: 19, isbn: "978-7-100-00646-0", title: "国富论",
    author: "亚当·斯密", publisher: "商务印书馆", year: 2019,
    category: "经济", cls: "F091.33", cover: "cover-eco",
    summary: "现代经济学的奠基之作，提出分工、看不见的手与自由贸易等核心思想。",
    copies: [
      { id: 1901, barcode: "C-1801", location: "南校园 E 区 10 架", status: "available" },
      { id: 1902, barcode: "C-1802", location: "南校园 E 区 10 架", status: "available" }
    ]
  },
  {
    id: 20, isbn: "978-7-5494-1873-1", title: "艺术的故事",
    author: "E. H. 贡布里希", publisher: "广西美术出版社", year: 2019,
    category: "艺术", cls: "J110.9", cover: "cover-art",
    summary: "从史前洞窟到现代艺术，用最通俗的语言讲清西方艺术史的脉络。",
    copies: [
      { id: 2001, barcode: "C-1901", location: "北校园 艺术阅览室", status: "available" },
      { id: 2002, barcode: "C-1902", location: "北校园 艺术阅览室", status: "available" }
    ]
  }
];

const READERS = [
  { id: 1, name: "reader1", display: "林一", role: "reader", card: "R2024001", dept: "计算机学院", active: true, type: "本科生" },
  { id: 2, name: "reader2", display: "陈默", role: "reader", card: "R2024002", dept: "软件工程学院", active: true, type: "本科生" },
  { id: 3, name: "reader3", display: "周舟", role: "reader", card: "R2024003", dept: "信息管理学院", active: true, type: "研究生" },
  { id: 9, name: "admin", display: "管理员", role: "admin", card: "A0001", dept: "图书馆", active: true, type: "馆员" }
];

const ANNOUNCEMENTS = [
  { date: "10/27", title: "中山大学举行《习近平谈治国理政》多语种图书捐赠仪式" },
  { date: "09/22", title: "图书馆 2026 年中秋节和国庆节开放安排" },
  { date: "07/10", title: "图书馆 2026 年暑假开放安排" },
  { date: "06/23", title: "关于从 Science Direct 数据库违规过量下载事件的处理公告" },
  { date: "06/10", title: "图书馆 2026 年端午节开放安排" },
  { date: "06/09", title: "2026 届毕业生图书归还及学位论文提交指引" }
];

const STATS = [
  { num: "640万", unit: "册", label: "馆藏纸质文献" },
  { num: "1.2万", unit: "个", label: "阅览座位" },
  { num: "26.8万", unit: "人次", label: "年度到馆读者" },
  { num: "4.6万", unit: "册次", label: "年度外借量" },
  { num: "186", unit: "场", label: "年度阅读活动" }
];

/* 初始借阅记录（reader1 已借两本） */
const INITIAL_LOANS = [
  { id: 1, reader: 1, copy: 102, book: 1, borrowed: "2026-11-08", due: "2026-12-08", returned: null, renewals: 0 },
  { id: 2, reader: 1, copy: 301, book: 3, borrowed: "2026-10-02", due: "2026-11-01", returned: null, renewals: 0 },
  { id: 3, reader: 1, copy: 701, book: 7, borrowed: "2026-09-12", due: "2026-10-12", returned: "2026-10-08", renewals: 0 },
  { id: 4, reader: 2, copy: 302, book: 3, borrowed: "2026-11-20", due: "2026-12-20", returned: null, renewals: 0 },
  { id: 5, reader: 2, copy: 702, book: 7, borrowed: "2026-11-25", due: "2026-12-25", returned: null, renewals: 0 }
];

const INITIAL_HOLDS = [
  { id: 1, reader: 1, book: 4, copy: null, expires: null, created: "2026-11-30" }
];
