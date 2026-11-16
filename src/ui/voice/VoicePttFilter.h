#pragma once

#include <QObject>
#include <QString>

#include <Qt>

namespace e2c::ui::voice {

// Application-wide push-to-talk key filter. QShortcut cannot observe key releases, so this
// event filter (installed on qApp) tracks hold/release of the configured key regardless of
// focus, ignoring auto-repeat.
class VoicePttFilter : public QObject {
  Q_OBJECT

public:
  explicit VoicePttFilter(QObject* parent = nullptr);

  // Accepts a single-key sequence string, e.g. "F9". Falls back to F9 when unparsable.
  void setHotkey(const QString& keySequence);
  Qt::Key hotkey() const {
    return key_;
  }

  bool eventFilter(QObject* watched, QEvent* event) override;

signals:
  void pttPressed();
  void pttReleased();

private:
  Qt::Key key_ = Qt::Key_F9;
  bool held_ = false;
};

} // namespace e2c::ui::voice
