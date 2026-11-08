// Temporary diagnostic: check that Qt WebEngine can render a hidden local page on Frame.
#include <QApplication>
#include <QTimer>
#include <QWebEngineView>
#include <QPixmap>
#include <cstdio>

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QWebEngineView view;
  view.resize(500, 500);
  view.setHtml("<html><body style='margin:0;background:#18283b;color:white;font:40px sans-serif'>"
               "<div style='padding:80px;background:linear-gradient(135deg,#30b9ff,#9d66ff)'>"
               "FrameWork</div></body></html>");
  view.show();
  QTimer::singleShot(3500, [&]() {
    const auto image = view.grab();
    std::printf("grab: %dx%d saved=%d\n", image.width(), image.height(),
                image.save("/tmp/framework-qt-renderer-probe.png", "PNG"));
    app.quit();
  });
  return app.exec();
}
