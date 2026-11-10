// Short-lived X11 clipboard helper. The "set" process owns the selection until replaced.
#include <QClipboard>
#include <QGuiApplication>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc != 2 || (std::strcmp(argv[1], "get") && std::strcmp(argv[1], "set"))) return 2;
  if (!std::getenv("DISPLAY")) setenv("DISPLAY", ":0", 0);
  QGuiApplication app(argc, argv);
  auto *clipboard = QGuiApplication::clipboard();
  if (!std::strcmp(argv[1], "get")) {
    const QByteArray data = clipboard->text().toUtf8();
    if (data.size() > 256 * 1024) return 3;
    return std::fwrite(data.constData(), 1, data.size(), stdout) == size_t(data.size()) ? 0 : 4;
  }
  QByteArray data;
  char buffer[8192];
  while (true) {
    const ssize_t count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
    if (count < 0) return 5;
    if (count == 0) break;
    if (data.size() + count > 256 * 1024) return 3;
    data.append(buffer, count);
  }
  clipboard->setText(QString::fromUtf8(data));
  std::puts("ready");
  std::fflush(stdout);
  QObject::connect(clipboard, &QClipboard::dataChanged, &app, [&]() {
    if (!clipboard->ownsClipboard() || clipboard->text().toUtf8() != data) app.quit();
  });
  return app.exec();
}
