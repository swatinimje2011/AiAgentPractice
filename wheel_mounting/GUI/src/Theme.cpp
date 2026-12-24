#include "GUI/Theme.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QString>
#include <QStyleFactory>

namespace wm {

namespace {
QPalette palette() {
  const QColor text("#1d2a3f"), faded("#8d9bb0");
  QPalette p;
  p.setColor(QPalette::Window, QColor(theme::kPage));
  p.setColor(QPalette::WindowText, text);
  p.setColor(QPalette::Base, QColor(theme::kCard));
  p.setColor(QPalette::AlternateBase, QColor("#f3f7fd"));
  p.setColor(QPalette::Text, text);
  p.setColor(QPalette::PlaceholderText, faded);
  p.setColor(QPalette::Button, QColor("#f7f9fd"));
  p.setColor(QPalette::ButtonText, text);
  p.setColor(QPalette::BrightText, Qt::white);
  p.setColor(QPalette::Light, Qt::white);
  p.setColor(QPalette::Midlight, QColor("#dfe7f2"));
  p.setColor(QPalette::Mid, QColor("#a9b8cd"));
  p.setColor(QPalette::Dark, QColor("#8a9ab2"));
  p.setColor(QPalette::Shadow, QColor("#5d6c84"));
  p.setColor(QPalette::Highlight, QColor(theme::kAccent));
  p.setColor(QPalette::HighlightedText, Qt::white);
  p.setColor(QPalette::Link, QColor(theme::kAccent));
  p.setColor(QPalette::ToolTipBase, QColor(theme::kNavy));
  p.setColor(QPalette::ToolTipText, Qt::white);
  for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, role, faded);
  p.setColor(QPalette::Disabled, QPalette::Base, QColor("#f1f4f9"));
  p.setColor(QPalette::Disabled, QPalette::Highlight, faded);
  return p;
}

// Input fields, check boxes and scroll bars are not listed: they take their colours from the palette.
constexpr const char* kStyleSheet = R"(
#navigation { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 @navy, stop:1 #1f4a86); border: none; outline: none; }
#navigation::item { color: #d5e1f3; border-left: 4px solid transparent; }
#navigation::item:hover { background: rgba(255, 255, 255, 28); color: white; }
#navigation::item:selected { background: @accent; color: white; border-left: 4px solid #7fd0ff; }

QStatusBar { background: @navy; color: #d5e1f3; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: white; }

QPushButton, QToolButton[autoRaise="false"] {
  background: @card; color: #1a57a8; border: 1px solid #9db8dc; border-radius: 5px; padding: 5px 12px;
}
QPushButton:hover, QToolButton[autoRaise="false"]:hover { background: @hover; border-color: @accent; }
QPushButton:pressed { background: #cfe1f8; }
QPushButton:focus { border-color: @accent; }
QPushButton[primary="true"], QPushButton:default, QToolButton[autoRaise="false"]:checked {
  background: @accent; color: white; border-color: @accent;
}
QPushButton[primary="true"]:hover, QPushButton:default:hover { background: #3a86ea; }
QPushButton[primary="true"]:pressed, QPushButton:default:pressed { background: #1757ab; }
QPushButton[primary="true"]:focus { border-color: @navy; }
QPushButton:disabled { background: #e6ebf3; color: #8d9bb0; border-color: #d3dbe8; }

QGroupBox { background: @card; border: 1px solid @border; border-radius: 8px; margin-top: 22px; padding-top: 4px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 2px; padding: 2px; color: @navy; }

QTabWidget::pane { background: @page; border: 1px solid @border; top: -1px; }
QTabBar::tab { background: #dbe5f3; color: #3d5273; border: 1px solid @border; padding: 7px 16px; margin-right: 2px;
               border-top-left-radius: 6px; border-top-right-radius: 6px; }
QTabBar::tab:hover { background: @hover; }
QTabBar::tab:selected { background: @page; color: @accent; border-top: 3px solid @accent; border-bottom-color: @page; }

QTableView { border: 1px solid @border; gridline-color: #dbe4f0; }
QHeaderView { background: #d9e5f6; }
QHeaderView::section { background: #d9e5f6; color: @navy; border: none; border-right: 1px solid @border;
                       border-bottom: 1px solid @border; padding: 3px 2px; }
QHeaderView::section:horizontal { border-bottom: 2px solid @accent; }

QToolTip { background: @navy; color: white; border: 1px solid @accent; padding: 3px; }
)";
}  // namespace

void applyTheme(QApplication& app) {
  app.setStyle(QStyleFactory::create("Fusion"));
  app.setPalette(palette());
  QString sheet = kStyleSheet;
  sheet.replace("@navy", theme::kNavy).replace("@accent", theme::kAccent).replace("@page", theme::kPage);
  sheet.replace("@card", theme::kCard).replace("@border", theme::kBorder).replace("@hover", theme::kHover);
  app.setStyleSheet(sheet);
}

}  // namespace wm
