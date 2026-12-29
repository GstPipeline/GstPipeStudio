// interface_test.cc – edit the public name without changing the underlying pad.
// SPDX-License-Identifier: MIT
#include <QApplication>
#include <QDialog>
#include <QTableWidget>
#include <QTimer>

#include "qtui/prompt/prompt.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::DialogPrompt prompt(nullptr);
  gps::qtui::PackageAnswer proposed{"filter", "", "", "/tmp/export"};
  proposed.ports = {{"id.sink", "id_sink", "ANY", false},
                    {"id.src", "id_src", "ANY", true}};
  QTimer::singleShot(0, [] {
    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    GPS_CHECK(dialog);
    if (!dialog) return;
    auto* table = dialog->findChild<QTableWidget*>();
    GPS_CHECK(table && table->rowCount() == 2);
    if (table && table->rowCount() == 2) {
      GPS_CHECK(table->item(0, 0)->text() == "Input");
      GPS_CHECK(table->item(1, 0)->text() == "Output");
      table->item(1, 2)->setText(" preview ");
    }
    dialog->accept();
  });
  const auto answer = prompt.AskPackage(proposed);
  GPS_CHECK(answer && answer->ports.size() == 2 &&
            answer->ports[0].name == "id_sink" &&
            answer->ports[1].name == "preview" &&
            answer->ports[1].target == "id.src");
  return gps::testing::Finish("interface_test");
}
