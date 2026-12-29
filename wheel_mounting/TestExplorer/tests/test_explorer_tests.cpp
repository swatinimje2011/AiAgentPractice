// The Test Explorer against a small sample program (sample.cpp).
#include "../../GUI/tests/QtTest.h"

#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>

#include "TestExplorer/ExplorerWindow.h"

using namespace wm;
using Status = TestCase::Status;

static QList<TestProgram> sample() { return {{"Sample", SAMPLE_PROGRAM}}; }
static QString key(const char* fullName) { return QString("Sample|%1|%2").arg(SAMPLE_PROGRAM, fullName); }
static bool idle(TestRunner& r) { return waitFor([&] { return r.state() == TestRunner::State::Idle; }, 15000); }

class TestRunnerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    r.discover();
    ASSERT_TRUE(idle(r));
    ASSERT_EQ(r.tests().size(), 11u);
  }
  Status status(const char* name) { return r.find(key(name))->status; }
  TestRunner r{sample()};
};

TEST_F(TestRunnerTest, ListsTestsWithTheirSource) {
  const TestCase* t = r.find(key("Bad.Fails"));
  ASSERT_TRUE(t);
  EXPECT_TRUE(t->file.endsWith("sample.cpp"));
  EXPECT_GT(t->line, 0);
  EXPECT_TRUE(r.find(key("All/Numbers.IsSmall/0")));
  EXPECT_EQ(r.count(Status::NotRun), 11);
}

TEST_F(TestRunnerTest, RunAllReportsEveryKindOfResult) {
  r.runAll(true);   // there is no build command: just runs
  ASSERT_TRUE(idle(r));
  EXPECT_EQ(status("Good.Passes"), Status::Passed);
  EXPECT_GE(r.find(key("Good.AlsoPasses"))->ms, 20);
  EXPECT_EQ(status("Bad.Fails"), Status::Failed);
  EXPECT_TRUE(r.find(key("Bad.Fails"))->output.contains("wrong sum"));
  EXPECT_EQ(status("Bad.Crashes"), Status::Failed);
  EXPECT_TRUE(r.find(key("Bad.Crashes"))->output.contains("crashed"));
  EXPECT_EQ(status("Bad.AfterTheCrash"), Status::Passed);   // goes on after the crash
  EXPECT_EQ(status("Other.IsSkipped"), Status::Skipped);
  EXPECT_EQ(status("Other.DISABLED_Off"), Status::Skipped);
  EXPECT_EQ(status("Other.PrintsWithoutLineEnd"), Status::Passed);
  EXPECT_EQ(status("All/Numbers.IsSmall/0"), Status::Passed);
  EXPECT_EQ(status("All/Numbers.IsSmall/1"), Status::Failed);
}

TEST_F(TestRunnerTest, RunsOnlyTheRequestedTests) {
  r.run({key("Good.Passes"), key("Bad.Fails")}, false);
  ASSERT_TRUE(idle(r));
  EXPECT_EQ(r.count(Status::Passed), 1);
  EXPECT_EQ(r.count(Status::Failed), 1);
  EXPECT_EQ(r.count(Status::NotRun), 9);
  r.discover();                                             // the results are kept
  ASSERT_TRUE(idle(r));
  EXPECT_EQ(status("Bad.Fails"), Status::Failed);
}

TEST_F(TestRunnerTest, StopEndsARunningTest) {
  qputenv("SAMPLE_SLOW", "1");
  r.run({key("Slow.TakesLong")}, false);
  qunsetenv("SAMPLE_SLOW");
  ASSERT_TRUE(waitFor([&] { return status("Slow.TakesLong") == Status::Running; }));
  r.stop();
  EXPECT_EQ(r.state(), TestRunner::State::Idle);
  EXPECT_EQ(status("Slow.TakesLong"), Status::NotRun);
}

TEST(TestRunner, BuildsFirstAndRunsNothingWhenTheBuildFails) {
  TestRunner good(sample(), {"sh", "-c", "echo compiling"});
  good.runAll(true);
  ASSERT_TRUE(idle(good));
  EXPECT_TRUE(good.buildLog().contains("compiling"));
  EXPECT_GT(good.count(Status::Passed), 0);                 // listed after the build, then run

  TestRunner bad(sample(), {"sh", "-c", "echo syntax error; exit 1"});
  bad.discover();
  ASSERT_TRUE(idle(bad));
  int failures = 0;
  QObject::connect(&bad, &TestRunner::buildFailed, [&] { ++failures; });
  bad.runAll(true);
  ASSERT_TRUE(idle(bad));
  EXPECT_EQ(failures, 1);
  EXPECT_TRUE(bad.buildLog().contains("syntax error"));
  EXPECT_EQ(bad.count(Status::NotRun), 11);

  TestRunner none(sample(), {"/no/such/build/tool"});
  none.runAll(true);
  EXPECT_TRUE(idle(none));
}

TEST(TestRunner, MissingProgramIsReported) {
  TestRunner r({{"Ghost", "/no/such/ghost_tests.out"}});
  r.discover();
  ASSERT_TRUE(idle(r));
  EXPECT_EQ(r.problems(), QStringList{"Ghost: ghost_tests.out is not built yet"});
}

TEST(TestRunner, ReadsTheProgramList) {
  QTemporaryDir dir;
  QFile f(dir.filePath("list.txt"));
  ASSERT_TRUE(f.open(QIODevice::WriteOnly));
  f.write("Model|/a/model_tests.out\n\nGUI|/b c/gui_tests.out\n");
  f.close();
  const auto list = TestRunner::readProgramList(f.fileName());
  ASSERT_EQ(list.size(), 2);
  EXPECT_EQ(list[1].module, "GUI");
  EXPECT_EQ(list[1].path, "/b c/gui_tests.out");
}

class ExplorerWindowTest : public ::testing::Test {
 protected:
  void SetUp() override {
    w.show();
    ASSERT_TRUE(idle(w.runner()));
    ASSERT_EQ(tree->topLevelItemCount(), 1);
    module = tree->topLevelItem(0);
  }
  QPushButton* button(const char* n) { return w.findChild<QPushButton*>(n); }
  QToolButton* filter(const char* n) { return w.findChild<QToolButton*>(n); }
  QTreeWidgetItem* item(const QString& text) {
    const auto found = tree->findItems(text, Qt::MatchStartsWith | Qt::MatchRecursive);
    return found.isEmpty() ? nullptr : found.first();
  }
  ExplorerWindow w{sample()};
  QTreeWidget* tree = w.findChild<QTreeWidget*>("tests");
  QTreeWidgetItem* module = nullptr;
};

TEST_F(ExplorerWindowTest, ShowsModuleSuiteAndTest) {
  EXPECT_EQ(module->text(0), "Sample  (0 / 11)");
  EXPECT_EQ(module->childCount(), 5);
  EXPECT_EQ(filter("filterAll")->text(), "All 11");
  EXPECT_FALSE(button("runSelected")->isEnabled());
  EXPECT_FALSE(button("runFailed")->isEnabled());
  EXPECT_FALSE(button("stop")->isEnabled());
}

TEST_F(ExplorerWindowTest, RunsASelectedSuite) {
  item("Good")->setSelected(true);
  button("runSelected")->click();
  EXPECT_TRUE(button("stop")->isEnabled());
  EXPECT_FALSE(button("runAll")->isEnabled());
  ASSERT_TRUE(idle(w.runner()));
  EXPECT_EQ(item("Good")->text(0), "Good  (2 / 2)");
  EXPECT_EQ(filter("filterPassed")->text(), "Passed 2");
}

TEST_F(ExplorerWindowTest, RunAllShowsTheFirstFailureAndFilters) {
  button("runAll")->click();
  ASSERT_TRUE(idle(w.runner()));
  EXPECT_EQ(filter("filterFailed")->text(), "Failed 3");
  EXPECT_TRUE(w.findChild<QPlainTextEdit*>("details")->toPlainText().contains("wrong sum"));
  filter("filterFailed")->click();
  EXPECT_TRUE(item("Good")->isHidden());
  EXPECT_FALSE(item("Fails")->isHidden());
  EXPECT_TRUE(item("AfterTheCrash")->isHidden());
  filter("filterAll")->click();
  w.findChild<QLineEdit*>("search")->setText("numbers");
  EXPECT_TRUE(item("Bad")->isHidden());
  EXPECT_FALSE(item("All/Numbers")->isHidden());
  button("runFailed")->click();                             // the search does not limit it
  EXPECT_EQ(w.runner().count(Status::Queued), 3);
  ASSERT_TRUE(idle(w.runner()));
}
