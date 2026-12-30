// words.h – text in a window, as the studio writes it.
// Secret: how a heading, a paragraph and a word to press look and wrap, and
// that a person's own text is never read as HTML.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_WORDS_WORDS_H_
#define GPS_QTUI_WORDS_WORDS_H_

#include <string_view>

#include <QDateTime>
#include <QLabel>
#include <QString>
#include <QToolButton>

namespace gps::qtui {

inline QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}
// "Today 15:04", "Yesterday 09:12", "19 Dec 2026 15:04".
QString WhenText(const QDateTime& when, const QDateTime& now);
QLabel* Title(const QString& text);  // over a part of it: "AI CLIENTS"
QLabel* Words(const QString& text);  // it wraps, and can be copied
// A button that is a word; look: its name in the theme, "LinkButton".
QToolButton* WordButton(const QString& text, const QString& look);

}  // namespace gps::qtui

#endif  // GPS_QTUI_WORDS_WORDS_H_
