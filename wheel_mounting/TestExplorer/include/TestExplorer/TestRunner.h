#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <memory>
#include <vector>

namespace wm {

/// A Google Test program and the module it belongs to.
struct TestProgram {
  QString module, path;
};

struct TestCase {
  enum class Status { NotRun, Queued, Running, Passed, Failed, Skipped };
  QString module, program, suite, name;
  QString file;            ///< source position
  int line = 0;
  Status status = Status::NotRun;
  int ms = 0;
  QString output;          ///< what the test printed; the messages if it failed
  QString fullName() const { return suite + "." + name; }
  QString key() const { return module + "|" + program + "|" + fullName(); }
};

/// Lists and runs the tests of several Google Test programs, optionally after a build.
/// Programs run side by side; a program that crashes is started again for its remaining tests.
class TestRunner : public QObject {
  Q_OBJECT
 public:
  enum class State { Idle, Building, Discovering, Running };

  /// `buildCommand`: program + arguments; empty = never build.
  explicit TestRunner(QList<TestProgram> programs, QStringList buildCommand = {}, QObject* parent = nullptr);
  ~TestRunner() override;

  /// Reads "module|path" lines, as written by CMake.
  static QList<TestProgram> readProgramList(const QString& file);

  const std::vector<TestCase>& tests() const { return tests_; }
  const TestCase* find(const QString& key) const;
  /// Programs whose tests could not be listed: "module: reason".
  QStringList problems() const { return problems_; }
  State state() const { return state_; }
  int count(TestCase::Status s) const;
  QString buildLog() const { return buildLog_; }

  void discover();
  void runAll(bool buildFirst);
  void run(const QSet<QString>& keys, bool buildFirst);
  void stop();

 signals:
  void stateChanged();
  void discovered();                    ///< tests() is new; results of known tests are kept
  void testChanged(const QString& key);
  void buildOutput(const QString& text);
  void buildFailed();
  void finished();                      ///< a run ended (all tests done, or stopped)

 private:
  struct Job {   // one program with the tests it still has to run
    QString path;
    QStringList pending;                // keys, in order
    bool complete = false;              // all tests of the program: no filter needed
    QString current, text;
    QByteArray buffer;
    std::unique_ptr<QProcess> process;
  };

  void start(bool buildFirst);
  void startBuild();
  void startTests();
  void startJobs();
  void launch(Job& job);
  void readLine(Job& job, const QString& line);
  void jobEnded(Job* job);
  void discoveryEnded();
  void setState(State s);
  void setStatus(const QString& key, TestCase::Status s, int ms = 0, const QString& output = {});
  static void release(std::unique_ptr<QProcess>& p);

  QList<TestProgram> programs_;
  QStringList buildCommand_;
  std::vector<TestCase> tests_;
  QHash<QString, int> index_;
  QStringList problems_;
  State state_ = State::Idle;
  bool runAfterDiscovery_ = false, requestAll_ = false;
  QSet<QString> request_;
  QString buildLog_;
  std::unique_ptr<QProcess> build_;
  std::vector<std::unique_ptr<QProcess>> listers_;
  int listing_ = 0;
  QTemporaryDir temp_;
  std::vector<std::unique_ptr<Job>> jobs_;
};

}  // namespace wm
