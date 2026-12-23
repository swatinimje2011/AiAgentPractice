#include "TestExplorer/ExplorerWindow.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace wm {

using Status = TestCase::Status;

namespace {
constexpr int kKeyRole = Qt::UserRole;        // tests only
constexpr int kNameRole = Qt::UserRole + 1;   // groups: name without the numbers
enum FilterId { kAll, kPassed, kFailed, kNotRun };

struct Look { QColor color; QString sign, text; };
Look look(Status s) {
  switch (s) {
    case Status::Passed: return {QColor(39, 174, 96), QString::fromUtf8("✓"), "Passed"};
    case Status::Failed: return {QColor(214, 48, 49), QString::fromUtf8("✕"), "Failed"};
    case Status::Running: return {QColor(41, 128, 185), QString::fromUtf8("▸"), "Running"};
    case Status::Queued: return {QColor(127, 179, 213), QString::fromUtf8("…"), "Waiting"};
    case Status::Skipped: return {QColor(230, 160, 20), "!", "Skipped"};
    default: return {QColor(160, 168, 172), QString::fromUtf8("–"), "Not run"};
  }
}

QIcon statusIcon(Status s) {
  static QHash<int, QIcon> cache;
  QIcon& icon = cache[static_cast<int>(s)];
  if (icon.isNull()) {
    QPixmap pix(32, 32);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(look(s).color);
    p.drawEllipse(2, 2, 28, 28);
    p.setPen(Qt::white);
    QFont f = p.font();
    f.setPixelSize(20);
    f.setBold(true);
    p.setFont(f);
    p.drawText(pix.rect(), Qt::AlignCenter, look(s).sign);
    icon = QIcon(pix);
  }
  return icon;
}

QString duration(qint64 ms) { return ms < 1000 ? QString("%1 ms").arg(ms) : QString("%1 s").arg(ms / 1000.0, 0, 'f', 1); }

void forEachTest(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& f) {
  if (item->data(0, kKeyRole).isValid()) f(item);
  for (int i = 0; i < item->childCount(); ++i) forEachTest(item->child(i), f);
}
}  // namespace

ExplorerWindow::ExplorerWindow(QList<TestProgram> programs, QStringList buildCommand, QWidget* parent)
    : QMainWindow(parent), runner_(std::move(programs), buildCommand) {
  setWindowTitle("Test Explorer - Automatic Wheel Mounting");
  resize(1150, 750);

  const auto button = [](const QString& text, const char* name, const QString& tip) {
    auto* b = new QPushButton(text);
    b->setObjectName(name);
    b->setToolTip(tip);
    return b;
  };
  runAll_ = button("Run All", "runAll", "Run the tests of all modules");
  runSelected_ = button("Run Selected", "runSelected", "Run the selected modules, test suites or tests");
  runFailed_ = button("Run Failed", "runFailed", "Run only the tests that failed");
  stop_ = button("Stop", "stop", "Stop the build or the tests");
  refresh_ = button("Refresh", "refresh", "Read the list of tests again");
  open_ = button("Open Source", "openSource", "Open the test in the editor (or double-click it)");
  build_ = new QCheckBox("Build before run");
  build_->setObjectName("buildFirst");
  build_->setToolTip("Build the project first, so that the tests check the current code");
  build_->setChecked(!buildCommand.isEmpty());
  build_->setVisible(!buildCommand.isEmpty());
  search_ = new QLineEdit;
  search_->setObjectName("search");
  search_->setPlaceholderText("Search tests");
  search_->setClearButtonEnabled(true);

  auto* bar = new QHBoxLayout;
  for (QWidget* b : std::initializer_list<QWidget*>{runAll_, runSelected_, runFailed_, stop_, refresh_, build_}) bar->addWidget(b);
  bar->addStretch();
  bar->addWidget(search_, 1);

  filter_ = new QButtonGroup(this);
  auto* filterBar = new QHBoxLayout;
  const char* names[] = {"filterAll", "filterPassed", "filterFailed", "filterNotRun"};
  for (int id = kAll; id <= kNotRun; ++id) {
    auto* b = new QToolButton;
    b->setObjectName(names[id]);
    b->setCheckable(true);
    b->setAutoRaise(true);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (id != kAll) b->setIcon(statusIcon(id == kPassed ? Status::Passed : id == kFailed ? Status::Failed : Status::NotRun));
    filter_->addButton(b, id);
    filterBar->addWidget(b);
  }
  filter_->button(kAll)->setChecked(true);
  filterBar->addStretch();

  tree_ = new QTreeWidget;
  tree_->setObjectName("tests");
  tree_->setHeaderLabels({"Test", "Duration"});
  tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  tree_->setContextMenuPolicy(Qt::CustomContextMenu);
  tree_->setExpandsOnDoubleClick(true);
  tree_->header()->setStretchLastSection(false);
  tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

  headline_ = new QLabel;
  headline_->setObjectName("headline");
  headline_->setWordWrap(true);
  headline_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  details_ = new QPlainTextEdit;
  details_->setObjectName("details");
  details_->setReadOnly(true);
  details_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  auto* right = new QWidget;
  auto* rightLay = new QVBoxLayout(right);
  rightLay->setContentsMargins(6, 0, 0, 0);
  rightLay->addWidget(headline_);
  rightLay->addWidget(details_, 1);
  rightLay->addWidget(open_, 0, Qt::AlignLeft);

  auto* split = new QSplitter;
  split->addWidget(tree_);
  split->addWidget(right);
  split->setChildrenCollapsible(false);
  split->setSizes({620, 530});

  progress_ = new QProgressBar;
  progress_->setObjectName("progress");
  progress_->setTextVisible(false);
  progress_->setFixedHeight(8);
  status_ = new QLabel;
  status_->setObjectName("status");

  auto* central = new QWidget;
  auto* lay = new QVBoxLayout(central);
  lay->addLayout(bar);
  lay->addLayout(filterBar);
  lay->addWidget(progress_);
  lay->addWidget(split, 1);
  lay->addWidget(status_);
  setCentralWidget(central);

  connect(runAll_, &QPushButton::clicked, this, [this] { runner_.runAll(build_->isChecked()); });
  connect(runSelected_, &QPushButton::clicked, this, &ExplorerWindow::runSelected);
  connect(runFailed_, &QPushButton::clicked, this, &ExplorerWindow::runFailed);
  connect(stop_, &QPushButton::clicked, &runner_, &TestRunner::stop);
  connect(refresh_, &QPushButton::clicked, &runner_, &TestRunner::discover);
  connect(open_, &QPushButton::clicked, this, &ExplorerWindow::openSource);
  connect(search_, &QLineEdit::textChanged, this, &ExplorerWindow::applyFilter);
  connect(filter_, &QButtonGroup::idClicked, this, &ExplorerWindow::applyFilter);
  connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { showingBuild_ = false; showDetails(); updateButtons(); });
  connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* i) { if (i->data(0, kKeyRole).isValid()) openSource(); });
  connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& at) {
    if (!tree_->itemAt(at)) return;
    QMenu menu;
    menu.addAction("Run", this, &ExplorerWindow::runSelected)->setEnabled(runSelected_->isEnabled());
    menu.addAction("Open Source", this, &ExplorerWindow::openSource)->setEnabled(open_->isEnabled());
    menu.exec(tree_->viewport()->mapToGlobal(at));
  });

  connect(&runner_, &TestRunner::discovered, this, &ExplorerWindow::rebuildTree);
  connect(&runner_, &TestRunner::testChanged, this, &ExplorerWindow::updateTest);
  connect(&runner_, &TestRunner::stateChanged, this, [this] {
    if (runner_.state() == TestRunner::State::Building) showBuildLog("Building the project ...");
    if (runner_.state() == TestRunner::State::Running) {
      clock_.start();
      planned_ = 0;
      if (showingBuild_) { showingBuild_ = false; showDetails(); }
    }
    updateButtons();
    updateSummary();
  });
  connect(&runner_, &TestRunner::buildOutput, this, [this](const QString& text) {
    if (!showingBuild_) return;
    details_->moveCursor(QTextCursor::End);
    details_->insertPlainText(text);
    details_->moveCursor(QTextCursor::End);
  });
  connect(&runner_, &TestRunner::buildFailed, this, [this] {
    showBuildLog("The build failed. No tests were run.");
    status_->setText("The build failed. No tests were run.");
  });
  connect(&runner_, &TestRunner::finished, this, [this] {
    applyFilter();
    updateSummary();
    status_->setText(status_->text() + "   Last run: " + duration(clock_.elapsed()));
    if (!tree_->selectedItems().isEmpty() || runner_.count(Status::Failed) == 0) return;
    for (const auto& t : runner_.tests())   // show the first failure
      if (t.status == Status::Failed && !items_[t.key()]->isHidden()) { tree_->setCurrentItem(items_[t.key()]); break; }
  });
  updateButtons();
  updateSummary();
  showDetails();
  runner_.discover();
}

void ExplorerWindow::rebuildTree() {
  QSet<QString> open, selected;   // keep what the user sees
  const auto path = [](QTreeWidgetItem* i) { return (i->parent() ? i->parent()->data(0, kNameRole).toString() + "|" : "") + i->data(0, kNameRole).toString(); };
  for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
    if ((*it)->isExpanded()) open << path(*it);
    if ((*it)->isSelected() && (*it)->data(0, kKeyRole).isValid()) selected << (*it)->data(0, kKeyRole).toString();
  }
  {
    const QSignalBlocker quiet(tree_);
    tree_->clear();
    items_.clear();
    QHash<QString, QTreeWidgetItem*> groups;
    const auto group = [&](const QString& id, const QString& name, QTreeWidgetItem* parent) {
      auto*& g = groups[id];
      if (!g) {
        g = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree_);
        g->setData(0, kNameRole, name);
        if (!parent) { QFont f = g->font(0); f.setBold(true); g->setFont(0, f); }
        g->setExpanded(open.contains(path(g)));
      }
      return g;
    };
    for (const auto& t : runner_.tests()) {
      auto* suite = group(t.module + "|" + t.suite, t.suite, group(t.module, t.module, nullptr));
      auto* item = new QTreeWidgetItem(suite, {t.name});
      item->setData(0, kKeyRole, t.key());
      items_.insert(t.key(), item);
      item->setSelected(selected.contains(t.key()));
    }
    for (const QString& p : runner_.problems()) {
      auto* item = new QTreeWidgetItem(tree_, {p});
      item->setIcon(0, statusIcon(Status::Skipped));
    }
  }
  for (const auto& t : runner_.tests()) updateTest(t.key());
  applyFilter();
  updateButtons();
  if (!showingBuild_) showDetails();
}

void ExplorerWindow::updateTest(const QString& key) {
  auto* item = items_.value(key);
  const TestCase* t = runner_.find(key);
  if (!item || !t) return;
  item->setIcon(0, statusIcon(t->status));
  const bool done = t->status == Status::Passed || t->status == Status::Failed || t->status == Status::Skipped;
  item->setText(1, done ? duration(t->ms) : QString());
  updateGroup(item->parent());
  updateGroup(item->parent()->parent());
  if (t->status == Status::Queued) ++planned_;
  updateSummary();
  if (!showingBuild_ && tree_->selectedItems().size() == 1 && item->isSelected()) showDetails();
}

void ExplorerWindow::updateGroup(QTreeWidgetItem* group) {
  int total = 0, ms = 0;
  QHash<Status, int> n;
  forEachTest(group, [&](QTreeWidgetItem* i) {
    const TestCase* t = runner_.find(i->data(0, kKeyRole).toString());
    if (!t) return;
    ++total;
    ++n[t->status];
    ms += t->ms;
  });
  Status s = Status::Passed;   // the most important state of its tests
  for (Status x : {Status::Running, Status::Failed, Status::Queued, Status::NotRun, Status::Skipped})
    if (n.value(x)) { s = x; break; }
  group->setIcon(0, statusIcon(s));
  group->setText(0, QString("%1  (%2 / %3)").arg(group->data(0, kNameRole).toString()).arg(n.value(Status::Passed)).arg(total));
  group->setToolTip(0, "passed / all tests");
  group->setText(1, ms ? duration(ms) : QString());
}

void ExplorerWindow::updateSummary() {
  const int total = static_cast<int>(runner_.tests().size()), passed = runner_.count(Status::Passed), failed = runner_.count(Status::Failed);
  filter_->button(kAll)->setText(QString("All %1").arg(total));
  filter_->button(kPassed)->setText(QString("Passed %1").arg(passed));
  filter_->button(kFailed)->setText(QString("Failed %1").arg(failed));
  filter_->button(kNotRun)->setText(QString("Not run %1").arg(total - passed - failed));

  const int left = runner_.count(Status::Queued) + runner_.count(Status::Running);
  const auto state = runner_.state();
  progress_->setRange(0, state == TestRunner::State::Building || state == TestRunner::State::Discovering ? 0 : std::max(planned_, 1));
  progress_->setValue(planned_ - left);
  progress_->setStyleSheet(QString("QProgressBar { border: none; background: #dfe4e6; } QProgressBar::chunk { background: %1; }")
                               .arg(look(failed ? Status::Failed : Status::Passed).color.name()));
  switch (state) {
    case TestRunner::State::Building: status_->setText("Building the project ..."); break;
    case TestRunner::State::Discovering: status_->setText("Reading the list of tests ..."); break;
    case TestRunner::State::Running: status_->setText(QString("Running: %1 of %2 done, %3 failed").arg(planned_ - left).arg(planned_).arg(failed)); break;
    default: status_->setText(QString("%1 tests, %2 passed, %3 failed").arg(total).arg(passed).arg(failed));
  }
}

void ExplorerWindow::updateButtons() {
  const bool idle = runner_.state() == TestRunner::State::Idle;
  runAll_->setEnabled(idle && (!runner_.tests().empty() || build_->isChecked()));
  runSelected_->setEnabled(idle && !selectedKeys().isEmpty());
  runFailed_->setEnabled(idle && runner_.count(Status::Failed) > 0);
  refresh_->setEnabled(idle);
  stop_->setEnabled(runner_.state() == TestRunner::State::Building || runner_.state() == TestRunner::State::Running);
  const auto sel = tree_->selectedItems();
  open_->setEnabled(sel.size() == 1 && sel[0]->data(0, kKeyRole).isValid());
}

void ExplorerWindow::applyFilter() {
  const QString text = search_->text().trimmed();
  const int id = filter_->checkedId();
  for (auto it = items_.begin(); it != items_.end(); ++it) {
    const TestCase* t = runner_.find(it.key());
    const bool passed = t->status == Status::Passed, failed = t->status == Status::Failed;
    const bool state = id == kAll || (id == kPassed && passed) || (id == kFailed && failed) || (id == kNotRun && !passed && !failed);
    it.value()->setHidden(!state || !(t->module + " " + t->fullName()).contains(text, Qt::CaseInsensitive));
  }
  const bool narrowed = !text.isEmpty() || id == kFailed;
  for (int m = 0; m < tree_->topLevelItemCount(); ++m) {
    auto* module = tree_->topLevelItem(m);
    if (module->childCount() == 0) continue;   // a program that is not built: always shown
    bool any = false;
    for (int s = 0; s < module->childCount(); ++s) {
      auto* suite = module->child(s);
      bool shown = false;
      for (int i = 0; i < suite->childCount(); ++i) shown |= !suite->child(i)->isHidden();
      suite->setHidden(!shown);
      if (narrowed && shown) suite->setExpanded(true);
      any |= shown;
    }
    module->setHidden(!any);
    if (narrowed && any) module->setExpanded(true);
  }
  updateButtons();
}

void ExplorerWindow::showBuildLog(const QString& headline) {
  showingBuild_ = true;
  headline_->setText("<b>" + headline + "</b>");
  details_->setPlainText(runner_.buildLog());
  details_->moveCursor(QTextCursor::End);
}

void ExplorerWindow::showDetails() {
  const auto sel = tree_->selectedItems();
  const TestCase* t = sel.size() == 1 ? runner_.find(sel[0]->data(0, kKeyRole).toString()) : nullptr;
  if (t) {
    headline_->setText(QString("<b>%1</b><br><span style='color:%2'>%3</span>&nbsp;&nbsp;%4:%5")
                           .arg(t->fullName().toHtmlEscaped(), look(t->status).color.name(), look(t->status).text, QFileInfo(t->file).fileName())
                           .arg(t->line));
    details_->setPlainText(t->output);
    return;
  }
  const auto keys = selectedKeys();
  headline_->setText(keys.isEmpty() ? QString("Select a test to see its result.") : QString("<b>%1 tests selected</b>").arg(keys.size()));
  QStringList failed;
  for (const auto& x : runner_.tests())
    if (x.status == Status::Failed && keys.contains(x.key())) failed << x.fullName() + "\n" + x.output;
  details_->setPlainText(failed.join("\n\n"));
}

QSet<QString> ExplorerWindow::selectedKeys() const {
  QSet<QString> keys;
  for (auto* s : tree_->selectedItems())
    forEachTest(s, [&](QTreeWidgetItem* i) { if (!i->isHidden()) keys << i->data(0, kKeyRole).toString(); });
  return keys;
}

void ExplorerWindow::runSelected() { runner_.run(selectedKeys(), build_->isChecked()); }

void ExplorerWindow::runFailed() {
  QSet<QString> keys;
  for (const auto& t : runner_.tests()) if (t.status == Status::Failed) keys << t.key();
  runner_.run(keys, build_->isChecked());
}

void ExplorerWindow::openSource() {
  const auto sel = tree_->selectedItems();
  const TestCase* t = sel.size() == 1 ? runner_.find(sel[0]->data(0, kKeyRole).toString()) : nullptr;
  if (!t) return;
  const QString code = QStandardPaths::findExecutable("code");
  if (code.isEmpty() || !QProcess::startDetached(code, {"--goto", QString("%1:%2").arg(t->file).arg(t->line)}))
    QDesktopServices::openUrl(QUrl::fromLocalFile(t->file));
}

}  // namespace wm
