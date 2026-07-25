#include "ui/voice/VoicePttFilter.h"

#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>

namespace e2c::ui::voice {

VoicePttFilter::VoicePttFilter(QObject* parent) : QObject(parent) {}

void VoicePttFilter::setHotkey(const QString& keySequence) {
  const QKeySequence sequence(keySequence);
  if (sequence.isEmpty()) {
    key_ = Qt::Key_F9;
    return;
  }
  key_ = sequence[0].key();
  if (key_ == Qt::Key_unknown) {
    key_ = Qt::Key_F9;
  }
}

bool VoicePttFilter::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) {
    return QObject::eventFilter(watched, event);
  }

  auto* keyEvent = static_cast<QKeyEvent*>(event);
  if (keyEvent->key() != key_ || keyEvent->isAutoRepeat()) {
    return QObject::eventFilter(watched, event);
  }

  if (event->type() == QEvent::KeyPress && !held_) {
    held_ = true;
    emit pttPressed();
  } else if (event->type() == QEvent::KeyRelease && held_) {
    held_ = false;
    emit pttReleased();
  }
  return true;
}

} // namespace e2c::ui::voice
