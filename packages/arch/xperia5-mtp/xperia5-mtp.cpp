#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const bool chinese = QLocale::system().language() == QLocale::Chinese;
    const auto text = [chinese](const char *english, const char *simplifiedChinese) {
        return QString::fromUtf8(chinese ? simplifiedChinese : english);
    };
    const QString unit = QStringLiteral("xperia5-mtp.service");
    const QString preferenceDirectory = QDir::homePath() + QStringLiteral("/.config/xperia5");
    const QString preferencePath = preferenceDirectory + QStringLiteral("/mtp-share");

    QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (folder.isEmpty() || folder == QDir::homePath())
        folder = QDir::home().filePath(QStringLiteral("Downloads"));
    QFile preference(preferencePath);
    if (preference.open(QIODevice::ReadOnly)) {
        auto saved = QString::fromUtf8(preference.readLine());
        if (saved.endsWith(QLatin1Char('\n')))
            saved.chop(1);
        if (!saved.isEmpty())
            folder = saved;
        preference.close();
    }

    QWidget window;
    window.setWindowTitle(text("USB File Transfer", "USB 文件传输"));
    auto *layout = new QVBoxLayout(&window);
    auto *heading = new QLabel(text("Shared folder", "共享文件夹"), &window);
    auto *path = new QLineEdit(folder, &window);
    path->setReadOnly(true);
    heading->setBuddy(path);
    auto *choose = new QPushButton(text("Choose folder…", "选择文件夹…"), &window);
    auto *toggle = new QPushButton(text("Enable MTP", "开启 MTP"), &window);
    auto *status = new QLabel(text("Checking status…", "正在检查状态…"), &window);
    auto *error = new QLabel(&window);
    status->setWordWrap(true);
    error->setWordWrap(true);
    error->hide();
    for (QWidget *widget : {static_cast<QWidget *>(heading), static_cast<QWidget *>(path),
                            static_cast<QWidget *>(choose), static_cast<QWidget *>(toggle),
                            static_cast<QWidget *>(status), static_cast<QWidget *>(error)})
        layout->addWidget(widget);
    path->setCursorPosition(0);
    toggle->setEnabled(false);
    choose->setEnabled(false);

    bool active = false;
    bool changing = false;
    QProcess action;
    QProcess query;
    QTimer timer;
    timer.setInterval(1000);
    const auto showError = [&](const QString &message) {
        error->setText(message);
        error->show();
    };
    const auto refresh = [&] {
        if (!changing && query.state() == QProcess::NotRunning)
            query.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), unit});
    };

    QObject::connect(&query, &QProcess::finished, &window, [&](int, QProcess::ExitStatus) {
        const auto result = query.readAllStandardOutput().trimmed();
        active = result == "active";
        const bool transitioning = result == "activating" || result == "deactivating";
        choose->setEnabled(!active && !changing && !transitioning);
        toggle->setEnabled(!changing && !transitioning);
        toggle->setText(active ? text("Disable MTP", "关闭 MTP") : text("Enable MTP", "开启 MTP"));
        if (transitioning)
            status->setText(text("Switching USB mode…", "正在切换 USB 模式…"));
        else if (active)
            status->setText(text("On · Open Xperia 5 → Shared files on the computer.",
                                 "已开启。请在电脑上打开「Xperia 5 → Shared files」。"));
        else if (result == "failed")
            status->setText(text("MTP failed to start.", "MTP 启动失败。"));
        else
            status->setText(text("Off", "已关闭"));
    });
    QObject::connect(choose, &QPushButton::clicked, &window, [&] {
        const auto selected = QFileDialog::getExistingDirectory(
            &window, text("Choose the folder to share", "选择要共享的文件夹"), path->text());
        if (selected.isEmpty())
            return;
        const QFileInfo directory(selected);
        if (!directory.isReadable() || !directory.isWritable() || !directory.isExecutable() ||
            directory.canonicalFilePath() == QStringLiteral("/") || selected.contains(QLatin1Char('\n'))) {
            showError(text("Choose a folder you can read and write.", "请选择你有读写权限的文件夹。"));
            return;
        }
        if (!QDir().mkpath(preferenceDirectory)) {
            showError(text("Could not save the shared folder.", "无法保存共享文件夹设置。"));
            return;
        }
        const auto contents = directory.canonicalFilePath().toUtf8() + '\n';
        QSaveFile target(preferencePath);
        if (!target.open(QIODevice::WriteOnly) || target.write(contents) != contents.size() ||
            !target.commit()) {
            showError(text("Could not save the shared folder.", "无法保存共享文件夹设置。"));
            return;
        }
        path->setText(directory.canonicalFilePath());
        path->setCursorPosition(0);
        error->hide();
    });
    QObject::connect(toggle, &QPushButton::clicked, &window, [&] {
        changing = true;
        choose->setEnabled(false);
        toggle->setEnabled(false);
        error->hide();
        status->setText(text("Switching USB mode…", "正在切换 USB 模式…"));
        action.start(QStringLiteral("systemctl"),
                     {active ? QStringLiteral("stop") : QStringLiteral("start"), unit});
    });
    QObject::connect(&action, &QProcess::finished, &window,
                     [&](int exitCode, QProcess::ExitStatus exitStatus) {
        changing = false;
        const auto details = QString::fromLocal8Bit(action.readAllStandardError()).trimmed();
        if (exitCode != 0 || exitStatus != QProcess::NormalExit)
            showError(details.isEmpty() ? text("Could not switch USB mode.", "无法切换 USB 模式。")
                                        : details);
        refresh();
    });
    QObject::connect(&timer, &QTimer::timeout, &window, refresh);
    timer.start();
    refresh();
    window.resize(340, window.sizeHint().height());
    window.show();
    return app.exec();
}
