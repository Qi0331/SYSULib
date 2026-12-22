#pragma once
#include <QString>

inline const QString libraryTheme = QStringLiteral(R"(
    QWidget { font:10pt "Microsoft YaHei UI"; color:#233d37; background:#f4f7f5; }
    QMainWindow { background:rgba(244,247,245,235); }
    QFrame#content { background:rgba(244,247,245,232); }
    QLabel { background:transparent; }
    QFrame#appbar { background:#103e36; }
    QLabel#masthead { font:bold 21pt "SimSun"; color:white; letter-spacing:3px; }
    QLabel#appbarSub { color:#cee0d8; letter-spacing:1px; }
    QPushButton#ghost { background:#20564b; color:white; border:1px solid #59857a; border-radius:8px; padding:8px 18px; }
    QPushButton#ghost:hover { background:#317162; }
    QLabel#heading { font:bold 16pt "Microsoft YaHei UI"; color:#163f35; padding:4px 0; }
    QLabel#caption { color:#586f69; }
    QListWidget#navigation { background:white; border:0; border-right:1px solid #dce6e1; padding:18px 10px; outline:0; }
    QListWidget#navigation::item { padding:13px 14px; margin:3px 0; border-radius:8px; color:#3d5750; }
    QListWidget#navigation::item:hover { background:#eef5f1; }
    QListWidget#navigation::item:selected { background:#d8eee4; color:#085644; font-weight:bold; }
    QLineEdit:focus, QComboBox:focus { border:1px solid #177461; }
    QHeaderView::section { background:#e6f0eb; color:#295449; border:0; padding:10px; font-weight:bold; }
    QTableWidget { background:white; alternate-background-color:#f8fbf9; border:1px solid #dbe6e0; border-radius:8px; selection-background-color:#d6ede3; selection-color:#123e33; }
    QTableWidget::item { padding:6px; border-bottom:1px solid #edf2ef; }
    QTableWidget::item:hover { background:#eaf5ee; }
    QDialogButtonBox QPushButton { min-width:58px; }
    QStatusBar { background:#eaf1ed; color:#45665c; padding:4px 10px; }
    QPushButton#favoriteButton { background:rgba(255,255,255,210); color:#c58d2e; border:1px solid #eadfc9; border-radius:8px; padding:2px; font-size:16pt; }
    QPushButton#favoriteButton:hover { background:#fff4d7; }
)");
