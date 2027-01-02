// pictures.cc – see pictures.h.
// SPDX-License-Identifier: MIT
#include "ui/debugger/pictures.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <QFontMetrics>
#include <QPainter>
#include <QPen>
#include <QPoint>
#include <QRect>
#include <QString>
#include <Qt>

#include "qtui/theme/theme.h"
#include "qtui/words/words.h"

namespace gps::ui {
namespace {

constexpr int kGap = 4;

void DrawName(QPainter& p, const std::string& name, const QRect& cell,
              bool right) {
  const QFontMetrics font = p.fontMetrics();
  const QString words =
      font.elidedText(qtui::Q(name), Qt::ElideMiddle, cell.width() / 2 - 34);
  const int width = font.horizontalAdvance(words) + 20;
  const QRect box(right ? cell.right() - width - 8 : cell.left() + 8,
                  cell.top() + 8, width, font.height() + 10);
  p.fillRect(box, qtui::Current().raised);
  p.setPen(qtui::Current().text);
  p.drawText(box, Qt::AlignCenter, words);
}

}  // namespace

Pictures::Pictures() { setMinimumSize(440, 230); }

void Pictures::Show(std::vector<NamedPicture> pictures) {
  pictures_ = std::move(pictures);
  setCursor(Wipes() ? Qt::SplitHCursor : Qt::ArrowCursor);
  update();
}

void Pictures::SetMode(bool wipe, bool names) {
  wipe_ = wipe;
  names_ = names;
  setCursor(Wipes() ? Qt::SplitHCursor : Qt::ArrowCursor);
  update();
}

bool Pictures::Wipes() const { return wipe_ && pictures_.size() == 2; }

void Pictures::Drag(const QMouseEvent& event) {
  if (!Wipes()) return;
  line_ = std::clamp(event.position().x() / width(), 0.0, 1.0);
  update();
}

void Pictures::changeEvent(QEvent* event) {
  if (qtui::IsSchemeChange(*event)) update();
  QWidget::changeEvent(event);
}

void Pictures::paintEvent(QPaintEvent* /*event*/) {
  const qtui::Colors& colors = qtui::Current();
  QPainter p(this);
  p.fillRect(rect(), colors.background);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.setRenderHint(QPainter::Antialiasing);
  const bool wipes = Wipes();
  const int count = static_cast<int>(pictures_.size());
  const int columns = wipes || count == 1 ? 1 : 2;
  const int rows = count > 2 ? 2 : 1;
  const int line = static_cast<int>(width() * line_);
  for (int i = 0; i < count; ++i) {
    const QImage& image = pictures_[static_cast<std::size_t>(i)].image;
    const QRect cell = (wipes ? rect()
                              : QRect(i % columns * width() / columns,
                                      i / columns * height() / rows,
                                      width() / columns, height() / rows))
                           .adjusted(kGap, kGap, -kGap, -kGap);
    p.save();
    if (wipes) {
      p.setClipRect(i == 0 ? QRect(0, 0, line, height())
                           : QRect(line, 0, width() - line, height()));
    }
    if (image.isNull()) {
      p.setPen(colors.muted);
      p.drawText(cell, Qt::AlignCenter, "No picture at this moment");
    } else {
      QRect at(QPoint(), image.size().scaled(cell.size(), Qt::KeepAspectRatio));
      at.moveCenter(cell.center());
      p.drawImage(at, image);
    }
    if (names_) {
      DrawName(p, pictures_[static_cast<std::size_t>(i)].name, cell,
               wipes && i == 1);
    }
    p.restore();
  }
  if (!wipes) return;
  const QPoint handle(line, height() / 2);
  p.setPen(QPen(colors.accent, 2));
  p.drawLine(line, 0, line, height());
  p.setBrush(colors.accent);
  p.drawEllipse(handle, 12, 12);
  p.setPen(colors.on_accent);
  p.drawText(QRect(handle - QPoint(12, 12), handle + QPoint(12, 12)),
             Qt::AlignCenter, "↔");
}

}  // namespace gps::ui
