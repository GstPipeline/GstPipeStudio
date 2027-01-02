// prompt.cc – see prompt.h.
// SPDX-License-Identifier: MIT
#include "qtui/prompt/prompt.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include "qtui/theme/theme.h"
#include "qtui/words/words.h"

namespace gps::qtui {
namespace {

constexpr QSize kLinesSize(640, 280);
constexpr int kAboutWidth = 460;
constexpr const char* kConfFilter = "Pipelines (*.conf)";

std::optional<std::string> Path(const QString& chosen, std::string& folder) {
  if (chosen.isEmpty()) return std::nullopt;
  folder = QFileInfo(chosen).absolutePath().toStdString();
  return chosen.toStdString();
}

// A folder's field, and the row it is in with Browse… beside it.
std::pair<QLineEdit*, QHBoxLayout*> FolderField(QDialog& dialog,
                                                const QString& folder) {
  auto* field = new QLineEdit(folder);
  auto* browse = new QPushButton("Browse…");
  auto* row = new QHBoxLayout;
  row->addWidget(field, 1);
  row->addWidget(browse);
  QObject::connect(browse, &QPushButton::clicked, &dialog, [&dialog, field] {
    const QString chosen =
        QFileDialog::getExistingDirectory(&dialog, "Folder", field->text());
    if (!chosen.isEmpty()) field->setText(chosen);
  });
  return {field, row};
}

}  // namespace

SaveAnswer DialogPrompt::AskSave(const std::string& name) {
  const auto answer = QMessageBox::question(
      parent_, "Unsaved changes",
      QString::fromStdString(name) + " has changes that are not saved.",
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  if (answer == QMessageBox::Save) return SaveAnswer::kSave;
  if (answer == QMessageBox::Discard) return SaveAnswer::kDontSave;
  return SaveAnswer::kCancel;
}

void DialogPrompt::ShowError(const std::string& text) {
  QMessageBox::warning(parent_, "GstPipeStudio", QString::fromStdString(text));
}

std::optional<std::string> DialogPrompt::AskName(const std::string& title,
                                                 const std::string& label,
                                                 const std::string& suggested) {
  bool ok = false;
  const QString text = QInputDialog::getText(
      parent_, QString::fromStdString(title), QString::fromStdString(label),
      QLineEdit::Normal, QString::fromStdString(suggested), &ok);
  if (!ok || text.trimmed().isEmpty()) return std::nullopt;
  return text.trimmed().toStdString();
}

std::optional<std::string> DialogPrompt::AskLines(
    const std::string& title, const std::string& label,
    const std::string& suggested) {
  QDialog dialog(parent_);
  dialog.setWindowTitle(Q(title));
  auto* words = new QLabel(Q(label));
  words->setWordWrap(true);
  auto* lines = new QPlainTextEdit(Q(suggested));
  lines->setObjectName("Field");
  lines->setFont(MonospaceFont());
  lines->setTabChangesFocus(true);
  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel);
  QPushButton* open = buttons->button(QDialogButtonBox::Open);
  open->setDefault(true);
  open->setShortcut(QKeySequence("Ctrl+Return"));
  auto* layout = new QVBoxLayout(&dialog);
  layout->setSpacing(12);
  layout->addWidget(words);
  layout->addWidget(lines, 1);
  layout->addWidget(buttons);
  const auto show = [open, lines] {
    open->setEnabled(!lines->toPlainText().trimmed().isEmpty());
  };
  QObject::connect(lines, &QPlainTextEdit::textChanged, &dialog, show);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  show();
  lines->selectAll();
  dialog.resize(kLinesSize);
  if (dialog.exec() != QDialog::Accepted) return std::nullopt;
  return lines->toPlainText().toStdString();
}

std::optional<std::string> DialogPrompt::AskOpenPath() {
  return Path(
      QFileDialog::getOpenFileName(
          parent_, "Open", QString::fromStdString(folder_), kConfFilter),
      folder_);
}

std::optional<std::string> DialogPrompt::AskSavePath() {
  QString chosen = QFileDialog::getSaveFileName(
      parent_, "Save as", QString::fromStdString(folder_), kConfFilter);
  if (!chosen.isEmpty() && QFileInfo(chosen).suffix().isEmpty()) {
    chosen += ".conf";
  }
  return Path(chosen, folder_);
}

std::optional<std::string> DialogPrompt::AskPicturePath(
    const std::string& suggested) {
  const QString png = "Picture for messages (*.png)";
  QString kind;
  QString chosen = QFileDialog::getSaveFileName(
      parent_, "Save as Picture", QDir(Q(folder_)).filePath(Q(suggested)),
      "Drawing for web pages, sharp at every size (*.svg);;" + png, &kind);
  const QString ending = QFileInfo(chosen).suffix();
  if (!chosen.isEmpty() && ending != "svg" && ending != "png") {
    chosen += kind == png ? ".png" : ".svg";
  }
  return Path(chosen, folder_);
}

std::optional<std::string> DialogPrompt::AskFolder(const std::string& title) {
  const QString chosen =
      QFileDialog::getExistingDirectory(parent_, Q(title), Q(folder_));
  if (chosen.isEmpty()) return std::nullopt;
  return chosen.toStdString();
}

std::vector<std::string> DialogPrompt::AskFiles(const std::string& title,
                                                const std::string& at,
                                                bool several) {
  const QString from = Q(at.empty() ? folder_ : at);
  const QStringList chosen =
      several
          ? QFileDialog::getOpenFileNames(parent_, Q(title), from)
          : QStringList(QFileDialog::getOpenFileName(parent_, Q(title), from));
  std::vector<std::string> paths;
  for (const QString& one : chosen) {
    if (auto path = Path(one, folder_)) paths.push_back(std::move(*path));
  }
  return paths;
}

std::optional<std::string> DialogPrompt::AskNewFile(const std::string& title,
                                                    const std::string& at) {
  return Path(QFileDialog::getSaveFileName(parent_, Q(title),
                                           Q(at.empty() ? folder_ : at)),
              folder_);
}

std::optional<std::string> DialogPrompt::AskProject(
    const std::string& location) {
  QDialog dialog(parent_);
  dialog.setWindowTitle("New Project");
  auto* name = new QLineEdit;
  name->setPlaceholderText("front-door");
  const auto [folder, folder_row] = FolderField(dialog, Q(location));
  auto* makes = new QLabel;
  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Create");
  auto* form = new QFormLayout(&dialog);
  form->addRow(
      new QLabel("A folder that keeps the pipelines of one job together."));
  form->addRow("Name", name);
  form->addRow("In the folder", folder_row);
  form->addRow(makes);
  form->addRow(buttons);
  const auto path = [&, folder = folder]() -> QString {
    const QString n = name->text().trimmed();
    const QString in = folder->text().trimmed();
    if (n.isEmpty() || n.startsWith('.') || n.contains('/') ||
        !QFileInfo(in).isAbsolute()) {
      return "";
    }
    return QDir::cleanPath(in + "/" + n);
  };
  const auto show = [&] {
    const QString p = path();
    const bool there = !p.isEmpty() && QFileInfo::exists(p);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(!p.isEmpty() && !there);
    makes->setText(p.isEmpty() ? ""
                   : there     ? p + " is there already"
                               : "Makes " + p);
  };
  QObject::connect(name, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(folder, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  show();
  dialog.resize(480, dialog.sizeHint().height());
  if (dialog.exec() != QDialog::Accepted) return std::nullopt;
  return path().toStdString();
}

std::optional<TemplateAnswer> DialogPrompt::AskTemplate(
    const TemplateQuestion& question) {
  QDialog dialog(parent_);
  dialog.setWindowTitle("Save as Template");
  auto* about = new QLabel(Q(question.about));
  about->setWordWrap(true);
  auto* name = new QLineEdit;
  name->setPlaceholderText("find-people");
  auto* in_place = new QCheckBox("Use it here too, in their place");
  in_place->setEnabled(question.why_not.empty());
  in_place->setChecked(question.why_not.empty());
  auto* why = new QLabel("Not here: " + Q(question.why_not));
  why->setWordWrap(true);
  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  auto* form = new QFormLayout(&dialog);
  form->addRow(about);
  form->addRow("Name", name);
  if (question.has_place) form->addRow(in_place);
  if (question.has_place && !question.why_not.empty()) form->addRow(why);
  form->addRow(buttons);
  const auto show = [buttons, name] {
    buttons->button(QDialogButtonBox::Save)
        ->setEnabled(!name->text().trimmed().isEmpty());
  };
  QObject::connect(name, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  show();
  name->setFocus();
  dialog.setMinimumWidth(kAboutWidth);
  dialog.resize(kAboutWidth, form->totalHeightForWidth(kAboutWidth));
  if (dialog.exec() != QDialog::Accepted) return std::nullopt;
  return TemplateAnswer{name->text().trimmed().toStdString(),
                        question.has_place && in_place->isChecked()};
}

std::optional<PackageAnswer> DialogPrompt::AskPackage(
    const PackageAnswer& proposed) {
  QDialog dialog(parent_);
  dialog.setWindowTitle("Export to Your Program");
  using Make = PackageAnswer::Make;
  auto* make = new QComboBox;
  make->addItem("Python class", static_cast<int>(Make::kPython));
  make->addItem("C++ class", static_cast<int>(Make::kCpp));
  make->addItem("Shared library (.so)", static_cast<int>(Make::kLibrary));
  make->setCurrentIndex(make->findData(static_cast<int>(proposed.make)));
  auto* about = new QLabel;
  auto* name = new QLineEdit(Q(proposed.name));
  auto* version = new QLineEdit(Q(proposed.version));
  version->setPlaceholderText("0.1.0");
  auto* description = new QLineEdit(Q(proposed.description));
  description->setPlaceholderText("A sentence with the name");
  const auto [folder, folder_row] = FolderField(dialog, Q(proposed.folder));
  auto* makes = new QLabel;
  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Export");
  auto* form = new QFormLayout(&dialog);
  form->addRow("Make", make);
  form->addRow(about);
  form->addRow("Name", name);
  form->addRow("Version", version);
  form->addRow("Description", description);
  form->addRow("Folder", folder_row);
  auto* ports = new QTableWidget(0, 3, &dialog);
  ports->setHorizontalHeaderLabels({"Direction", "Open pad", "Runtime name"});
  ports->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  ports->verticalHeader()->hide();
  for (const auto& port : proposed.ports) {
    const int row = ports->rowCount();
    ports->insertRow(row);
    auto* direction = new QTableWidgetItem(port.output ? "Output" : "Input");
    auto* target = new QTableWidgetItem(Q(port.target));
    direction->setFlags(Qt::ItemIsEnabled);
    target->setFlags(Qt::ItemIsEnabled);
    target->setToolTip(Q(port.caps));
    ports->setItem(row, 0, direction);
    ports->setItem(row, 1, target);
    ports->setItem(row, 2, new QTableWidgetItem(Q(port.name)));
  }
  if (!proposed.ports.empty()) {
    form->addRow(
        new QLabel("Pipeline interface — edit runtime names for this export."));
    form->addRow(ports);
  } else {
    ports->hide();
  }
  if (!proposed.parameters.empty()) {
    QStringList names;
    for (const auto& param : proposed.parameters) names << Q(param);
    auto* list = new QLabel(names.join(", "));
    list->setWordWrap(true);
    form->addRow("Parameters", list);
  }
  form->addRow(makes);
  form->addRow(buttons);
  const auto wanted = [make] {
    return static_cast<Make>(make->currentData().toInt());
  };
  const auto show = [&, folder = folder] {
    const QString n = name->text().trimmed(), f = folder->text().trimmed();
    const bool library = wanted() == Make::kLibrary;
    form->setRowVisible(version, library);
    form->setRowVisible(description, library);
    about->setText(
        library ? "One file that Python and C++ programs load, with examples "
                  "and a guide beside it."
                : "Readable code that calls GStreamer and nothing of ours: "
                  "yours to change and keep.");
    buttons->button(QDialogButtonBox::Ok)
        ->setEnabled(!n.isEmpty() && QFileInfo(f).isAbsolute());
    const QString made = library
                             ? "/lib" + n + ".so and " + f + "/INTEGRATION.md"
                         : wanted() == Make::kPython
                             ? "/" + n + ".py"
                             : "/" + n + ".hpp, main.cpp and CMakeLists.txt";
    makes->setText(n.isEmpty() || f.isEmpty() ? "" : "Makes " + f + made);
  };
  QObject::connect(make, &QComboBox::currentIndexChanged, &dialog, show);
  QObject::connect(name, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(folder, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  show();
  if (dialog.exec() != QDialog::Accepted) return std::nullopt;
  PackageAnswer result{name->text().trimmed().toStdString(),
                       version->text().trimmed().toStdString(),
                       description->text().trimmed().toStdString(),
                       folder->text().trimmed().toStdString()};
  result.ports = proposed.ports;
  result.make = wanted();
  for (int i = 0; i < ports->rowCount(); ++i) {
    result.ports[i].name = ports->item(i, 2)->text().trimmed().toStdString();
  }
  return result;
}

std::optional<ElementAnswer> DialogPrompt::AskElement(
    const std::vector<std::string>& kinds) {
  QDialog dialog(parent_);
  dialog.setWindowTitle("New Custom Element");
  auto* id = new QLineEdit;
  id->setPlaceholderText("my_filter");
  auto* name = new QLineEdit;
  name->setPlaceholderText("My filter");
  auto* kind = new QComboBox;
  for (const std::string& k : kinds) kind->addItem(Q(k));
  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Create");
  auto* form = new QFormLayout(&dialog);
  form->addRow(new QLabel(
      "An element of your own. It opens in a tab, where you write it "
      "as a script or in C++, and try it on a test picture."));
  id->setToolTip(
      "How pipelines call it. Written in lowercase, with _ for spaces");
  form->addRow("Short name", id);
  form->addRow("Title", name);
  form->addRow("Kind", kind);
  form->addRow(buttons);
  const auto show = [&] {
    buttons->button(QDialogButtonBox::Ok)
        ->setEnabled(!id->text().trimmed().isEmpty());
  };
  QObject::connect(id, &QLineEdit::textChanged, &dialog, show);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                   &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                   &QDialog::reject);
  show();
  if (dialog.exec() != QDialog::Accepted) return std::nullopt;
  const QString n = name->text().trimmed();
  return ElementAnswer{id->text().trimmed().toStdString(),
                       (n.isEmpty() ? id->text().trimmed() : n).toStdString(),
                       kind->currentIndex()};
}

std::optional<std::string> DialogPrompt::AskChoice(
    const std::string& title, const std::string& label,
    const std::vector<std::string>& choices) {
  QStringList items;
  for (const std::string& c : choices) items << Q(c);
  bool ok = false;
  const QString chosen =
      QInputDialog::getItem(parent_, Q(title), Q(label), items, 0, false, &ok);
  if (!ok || chosen.isEmpty()) return std::nullopt;
  return chosen.toStdString();
}

bool DialogPrompt::AskWhether(const std::string& title, const std::string& text,
                              const std::string& yes) {
  QMessageBox box(QMessageBox::Question, Q(title), Q(text), QMessageBox::Cancel,
                  parent_);
  box.setTextFormat(Qt::PlainText);
  QPushButton* button = box.addButton(Q(yes), QMessageBox::AcceptRole);
  box.setDefaultButton(button);
  box.exec();
  return box.clickedButton() == button;
}

void DialogPrompt::ShowAddress(const std::string& address) {
  QDesktopServices::openUrl(QUrl::fromEncoded(QByteArray(address.c_str())));
}

void DialogPrompt::ShowFile(const std::string& path) {
  QDesktopServices::openUrl(QUrl::fromLocalFile(Q(path)));
}

}  // namespace gps::qtui
