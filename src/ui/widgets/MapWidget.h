#pragma once

#include <QWebEngineView>

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
 public:
  explicit MapWidget(QWidget *parent = nullptr);

  void centerOn(double latitude, double longitude);

 private:
  void loadMap(double latitude, double longitude);
};

}  // namespace e2c::ui::widgets
