#include "TestExplorer/TestRunner.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <algorithm>

namespace wm {

using Status = TestCase::Status;

namespace {
constexpr int kProgramsAtOnce = 4;

QProcessEnvironment testEnvironment() {
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("QT_QPA_PLATFORM", "offscreen");   // GUI tests open no windows
  env.insert("OMP_NUM_THREADS", "1");           // programs already run side by side
  for (const char* v : {"GTEST_FILTER", "GTEST_OUTPUT", "GTEST_COLOR"}) env.remove(v);
  return env;
}
}  // namespace

TestRunner::TestRunner(QList<TestProgram> programs, QStringList buildCommand, QObject* parent)
    : QObject(parent), programs_(std::move(programs)), buildCommand_(std::move(buildCommand)) {}

TestRunner::~TestRunner() {
  release(build_);
  for (auto& p : listers_) release(p);
  for (auto& j : jobs_) release(j->process);
}

/// Ends a process without any further signal from it. Safe inside a slot of that process.
void TestRunner::release(std::unique_ptr<QProcess>& p) {
  if (!p) return;
  p->disconnect();
  if (p->state() != QProcess::NotRunning) {
    p->kill();
    p->waitForFinished(2000);
  }
  p.release()->deleteLater();
}

QList<TestProgram> TestRunner::readProgramList(const QString& file) {
  QList<TestProgram> out;
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) return out;
  for (const QString& line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
    const auto bar = line.indexOf('|');
    if (bar > 0) out.append({line.left(bar).trimmed(), line.mid(bar + 1).trimmed()});
  }
  return out;
}

const TestCase* TestRunner::find(const QString& key) const {
  const auto it = index_.find(key);
  return it == index_.end() ? nullptr : &tests_[static_cast<std::size_t>(*it)];
}

int TestRunner::count(Status s) const {
  return static_cast<int>(std::count_if(tests_.begin(), tests_.end(), [s](const TestCase& t) { return t.status == s; }));
}

void TestRunner::setState(State s) {
  if (state_ == s) return;
  state_ = s;
  emit stateChanged();
}

void TestRunner::setStatus(const QString& key, Status s, int ms, const QString& output) {
  const auto it = index_.find(key);
  if (it == index_.end()) return;
  auto& t = tests_[static_cast<std::size_t>(*it)];
  t.status = s;
  t.ms = ms;
  t.output = output;
  emit testChanged(key);
}

// ---- list the tests ----

void TestRunner::discover() {
  if (state_ == State::Running || state_ == State::Discovering) return;
  for (auto& p : listers_) release(p);
  listers_.clear();
  problems_.clear();
  setState(State::Discovering);
  listing_ = static_cast<int>(programs_.size());
  for (int i = 0; i < programs_.size(); ++i) {
    const QString json = temp_.filePath(QString("list%1.json").arg(i));
    QFile::remove(json);
    auto p = std::make_unique<QProcess>();
    p->setProcessEnvironment(testEnvironment());
    p->setProcessChannelMode(QProcess::MergedChannels);
    const auto done = [this] { if (--listing_ == 0) discoveryEnded(); };
    connect(p.get(), &QProcess::finished, this, done);
    connect(p.get(), &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) done(); });
    listers_.push_back(std::move(p));
    listers_.back()->start(programs_[i].path, {"--gtest_list_tests", "--gtest_output=json:" + json});
  }
  if (programs_.isEmpty()) QTimer::singleShot(0, this, [this] { if (state_ == State::Discovering) discoveryEnded(); });
}

void TestRunner::discoveryEnded() {
  std::vector<TestCase> found;
  for (int i = 0; i < programs_.size(); ++i) {
    const auto& p = programs_[i];
    QFile f(temp_.filePath(QString("list%1.json").arg(i)));
    const auto doc = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
    if (!doc.isObject()) {
      problems_ << QString("%1: %2").arg(p.module, QFileInfo::exists(p.path) ? "the tests of " + QFileInfo(p.path).fileName() + " cannot be listed"
                                                                              : QFileInfo(p.path).fileName() + " is not built yet");
      continue;
    }
    for (const auto& s : doc["testsuites"].toArray())
      for (const auto& c : s.toObject()["testsuite"].toArray()) {
        const auto o = c.toObject();
        TestCase t;
        t.module = p.module;
        t.program = p.path;
        t.suite = s.toObject()["name"].toString();
        t.name = o["name"].toString();
        t.file = o["file"].toString();
        t.line = o["line"].toInt();
        if (const TestCase* old = find(t.key())) { t.status = old->status; t.ms = old->ms; t.output = old->output; }
        found.push_back(t);
      }
  }
  tests_ = std::move(found);
  index_.clear();
  for (std::size_t i = 0; i < tests_.size(); ++i) index_.insert(tests_[i].key(), static_cast<int>(i));
  emit discovered();
  if (runAfterDiscovery_) startTests();
  else setState(State::Idle);
}

// ---- build ----

void TestRunner::runAll(bool buildFirst) {
  if (state_ != State::Idle) return;
  requestAll_ = true;
  request_.clear();
  start(buildFirst);
}

void TestRunner::run(const QSet<QString>& keys, bool buildFirst) {
  if (state_ != State::Idle || keys.isEmpty()) return;
  requestAll_ = false;
  request_ = keys;
  start(buildFirst);
}

void TestRunner::start(bool buildFirst) {
  if (buildFirst && !buildCommand_.isEmpty()) startBuild();
  else startTests();
}

void TestRunner::startBuild() {
  buildLog_.clear();
  setState(State::Building);
  release(build_);
  build_ = std::make_unique<QProcess>();
  build_->setProcessChannelMode(QProcess::MergedChannels);
  const auto read = [this] {
    const QString text = QString::fromUtf8(build_->readAll());
    buildLog_ += text;
    emit buildOutput(text);
  };
  const auto failed = [this] {
    setState(State::Idle);
    emit buildFailed();
  };
  connect(build_.get(), &QProcess::readyRead, this, read);
  connect(build_.get(), &QProcess::errorOccurred, this, [this, failed](QProcess::ProcessError e) {
    if (e != QProcess::FailedToStart) return;
    buildLog_ += build_->errorString();
    failed();
  });
  connect(build_.get(), &QProcess::finished, this, [this, read, failed](int code, QProcess::ExitStatus status) {
    read();
    if (code != 0 || status != QProcess::NormalExit) return failed();
    runAfterDiscovery_ = true;   // the build may have added or removed tests
    discover();
  });
  build_->start(buildCommand_.first(), buildCommand_.mid(1));
}

// ---- run ----

void TestRunner::startTests() {
  runAfterDiscovery_ = false;
  jobs_.clear();
  QHash<QString, int> total;
  for (const auto& t : tests_) ++total[t.program];
  for (const auto& t : tests_) {
    if (!requestAll_ && !request_.contains(t.key())) continue;
    if (jobs_.empty() || jobs_.back()->path != t.program) {
      jobs_.push_back(std::make_unique<Job>());
      jobs_.back()->path = t.program;
    }
    jobs_.back()->pending << t.key();
  }
  for (auto& j : jobs_) j->complete = j->pending.size() == total[j->path];
  setState(State::Running);
  for (const auto& j : jobs_)
    for (const QString& key : j->pending) setStatus(key, Status::Queued);
  startJobs();
}

void TestRunner::startJobs() {
  int active = 0;
  for (const auto& j : jobs_) active += j->process != nullptr;
  for (std::size_t i = 0; i < jobs_.size() && active < kProgramsAtOnce; ++i)
    if (!jobs_[i]->process && !jobs_[i]->pending.isEmpty()) {
      launch(*jobs_[i]);
      ++active;
    }
  if (active == 0) {
    jobs_.clear();
    setState(State::Idle);
    emit finished();
  }
}

void TestRunner::launch(Job& job) {
  job.current.clear();
  job.text.clear();
  job.buffer.clear();
  job.process = std::make_unique<QProcess>();
  auto* p = job.process.get();
  p->setProcessEnvironment(testEnvironment());
  p->setProcessChannelMode(QProcess::MergedChannels);
  const auto read = [this, &job, p] {
    job.buffer += p->readAll();
    for (qsizetype end; (end = job.buffer.indexOf('\n')) >= 0; job.buffer.remove(0, end + 1)) readLine(job, QString::fromUtf8(job.buffer.left(end)));
  };
  connect(p, &QProcess::readyRead, this, read);
  connect(p, &QProcess::finished, this, [this, &job, read] { read(); jobEnded(&job); });
  connect(p, &QProcess::errorOccurred, this, [this, &job](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) jobEnded(&job); });
  QStringList args{"--gtest_color=no"};
  if (!job.complete) {
    QStringList names;
    for (const QString& key : job.pending) names << find(key)->fullName();
    args << "--gtest_filter=" + names.join(':');
  }
  p->start(job.path, args);
}

void TestRunner::readLine(Job& job, const QString& line) {
  // "[ RUN      ] Suite.Name" / "[       OK ] Suite.Name (12 ms)" / "[  FAILED  ] Suite.Name, where GetParam() = 5 (12 ms)"
  static const QRegularExpression re(R"(^(.*)\[\s*(RUN|OK|FAILED|SKIPPED)\s*\] ([^\s,]+)(?:.*\((\d+) ms\))?$)");
  const auto m = re.match(line);
  const QString key = m.hasMatch() ? find(job.pending.value(0)) ? find(job.pending.value(0))->module + "|" + job.path + "|" + m.captured(3) : QString() : QString();
  if (m.captured(2) == "RUN" && job.pending.contains(key)) {
    job.current = key;
    job.text.clear();
    setStatus(key, Status::Running);
  } else if (!job.current.isEmpty() && key == job.current && !m.captured(4).isEmpty()) {
    if (!m.captured(1).isEmpty()) job.text += m.captured(1) + '\n';   // text printed without a line end
    const QString kind = m.captured(2);
    job.pending.removeOne(key);
    job.current.clear();
    setStatus(key, kind == "OK" ? Status::Passed : kind == "SKIPPED" ? Status::Skipped : Status::Failed, m.captured(4).toInt(), job.text.trimmed());
  } else if (!job.current.isEmpty()) {
    job.text += line + '\n';
  }
}

void TestRunner::jobEnded(Job* job) {
  const auto& p = *job->process;
  const bool started = p.error() != QProcess::FailedToStart;
  const bool clean = started && p.exitStatus() == QProcess::NormalExit && job->current.isEmpty();
  if (!job->current.isEmpty()) {   // crashed inside a test: go on with the others
    const QString key = job->current;
    job->pending.removeOne(key);
    job->complete = false;
    const QString how = p.exitStatus() == QProcess::CrashExit ? "The test program crashed in this test." : "The test program ended in this test.";
    setStatus(key, Status::Failed, 0, (job->text + QString::fromUtf8(job->buffer) + "\n" + how).trimmed());
  } else {
    const QStringList rest = job->pending;
    job->pending.clear();
    for (const QString& key : rest) {   // clean: a disabled test
      if (clean) setStatus(key, find(key)->fullName().contains("DISABLED_") ? Status::Skipped : Status::NotRun);
      else setStatus(key, Status::Failed, 0, started ? "The test program ended before this test." : "Cannot start " + job->path + ": " + p.errorString());
    }
  }
  release(job->process);
  startJobs();
}

void TestRunner::stop() {
  if (state_ == State::Idle) return;
  const bool running = state_ == State::Running;
  runAfterDiscovery_ = false;
  if (state_ == State::Discovering) return;   // ends by itself in a moment, without a run
  release(build_);
  QStringList open;
  for (auto& j : jobs_) {
    release(j->process);
    open += j->pending;
  }
  jobs_.clear();
  for (const QString& key : open) setStatus(key, Status::NotRun);
  setState(State::Idle);
  if (running) emit finished();
}

}  // namespace wm
