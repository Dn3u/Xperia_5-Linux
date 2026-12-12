// SPDX-License-Identifier: MIT
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QTransform>
#include <QVBoxLayout>
#include <QWidget>

#include <optional>
#include <utility>

class CameraWindow : public QWidget
{
    Q_OBJECT

public:
    CameraWindow()
    {
        setWindowTitle(tr("Xperia Camera"));
        resize(450, 520);
        image_.setAlignment(Qt::AlignCenter);
        image_.setMinimumSize(240, 180);
        image_.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        image_.setStyleSheet(QStringLiteral("background: black; color: white;"));
        image_.setText(tr("Opening camera…"));

        camera_.addItem(tr("Main"), QStringLiteral("main"));
        camera_.addItem(tr("Ultra-wide"), QStringLiteral("ultrawide"));
        camera_.addItem(tr("Telephoto"), QStringLiteral("tele"));
        camera_.addItem(tr("Front"), QStringLiteral("front"));
        rotation_.addItem(tr("Automatic rotation"), AutoRotation);
        rotation_.addItem(tr("Rotate 180°"), 180);
        rotation_.addItem(tr("Rotate 90° right"), 90);
        rotation_.addItem(tr("No rotation"), 0);
        rotation_.addItem(tr("Rotate 90° left"), 270);
        mirror_.setText(tr("Mirror output"));
        audio_.setText(tr("Record microphone"));
        audio_.setChecked(true);
        photo_.setText(tr("Take photo"));
        record_.setText(tr("Record"));
        status_.setWordWrap(true);

        auto *settings = new QHBoxLayout;
        settings->addWidget(&camera_);
        settings->addWidget(&rotation_);
        auto *options = new QHBoxLayout;
        options->addWidget(&mirror_);
        options->addWidget(&audio_);
        auto *actions = new QHBoxLayout;
        actions->addWidget(&photo_);
        actions->addWidget(&record_);
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(&image_, 1);
        layout->addLayout(settings);
        layout->addLayout(options);
        layout->addLayout(actions);
        layout->addWidget(&status_);

        const auto refresh = [this] { transition(Mode::Preview); };
        connect(&camera_, &QComboBox::activated, this, refresh);
        connect(&rotation_, &QComboBox::activated, this, [this] { showFrame(); });
        connect(&mirror_, &QCheckBox::clicked, this, [this] { showFrame(); });
        connect(&photo_, &QPushButton::clicked, this, [this] { transition(Mode::Photo); });
        connect(&record_, &QPushButton::clicked, this, [this] {
            transition(active_ == Mode::Video && process_.state() != QProcess::NotRunning
                           ? Mode::Preview : Mode::Video);
        });

        connect(&process_, &QProcess::readyReadStandardOutput, this, [this] { updatePreview(); });
        connect(&process_, &QProcess::readyReadStandardError, this, [this] {
            stderr_ = (stderr_ + process_.readAllStandardError()).right(8192);
        });
        connect(&process_, &QProcess::finished, this,
                [this](int code, QProcess::ExitStatus result) { handleExit(code, result); });
        connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                status_.setText(process_.errorString());
                updateButtons();
            }
        });
        stopTimer_.setSingleShot(true);
        connect(&stopTimer_, &QTimer::timeout, &process_, &QProcess::kill);
        auto bus = QDBusConnection::systemBus();
        bus.connect(sensorService(), sensorPath(), QStringLiteral("org.freedesktop.DBus.Properties"),
                    QStringLiteral("PropertiesChanged"), this,
                    SLOT(sensorPropertiesChanged(QString,QVariantMap,QStringList)));
        auto *watcher = new QDBusServiceWatcher(sensorService(), bus,
                                                QDBusServiceWatcher::WatchForRegistration, this);
        connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] { claimOrientation(); });
        QTimer::singleShot(0, this, &CameraWindow::claimOrientation);
        QTimer::singleShot(0, this, refresh);
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (process_.state() == QProcess::NotRunning) {
            event->accept();
            return;
        }
        closing_ = true;
        next_.reset();
        requestStop();
        event->ignore();
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        showFrame();
    }

private:
    enum class Mode { Preview, Photo, Video };
    static constexpr int AutoRotation = -1;
    static constexpr int PreviewWidth = 320;
    static constexpr int PreviewHeight = 240;
    static constexpr int FrameBytes = PreviewWidth * PreviewHeight * 4;

    static QString sensorService() { return QStringLiteral("net.hadess.SensorProxy"); }
    static QString sensorPath() { return QStringLiteral("/net/hadess/SensorProxy"); }

    void claimOrientation()
    {
        const auto bus = QDBusConnection::systemBus();
        auto claim = QDBusMessage::createMethodCall(sensorService(), sensorPath(), sensorService(),
                                                    QStringLiteral("ClaimAccelerometer"));
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(claim, 2000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](auto *result) {
            const QDBusPendingReply<> claimed = *result;
            result->deleteLater();
            if (claimed.isError())
                return;
            auto get = QDBusMessage::createMethodCall(sensorService(), sensorPath(),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
            get << sensorService() << QStringLiteral("AccelerometerOrientation");
            auto *property = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get, 2000), this);
            connect(property, &QDBusPendingCallWatcher::finished, this, [this](auto *response) {
                const QDBusPendingReply<QDBusVariant> orientation = *response;
                response->deleteLater();
                if (!orientation.isError())
                    setOrientation(orientation.value().variant().toString());
            });
        });
    }

private Q_SLOTS:
    void sensorPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
    {
        if (interface == sensorService())
            setOrientation(changed.value(QStringLiteral("AccelerometerOrientation")).toString());
    }

private:
    void setOrientation(const QString &orientation)
    {
        if (orientation == QStringLiteral("normal"))
            deviceRotation_ = 0;
        else if (orientation == QStringLiteral("left-up"))
            deviceRotation_ = 90;
        else if (orientation == QStringLiteral("bottom-up"))
            deviceRotation_ = 180;
        else if (orientation == QStringLiteral("right-up"))
            deviceRotation_ = 270;
        else
            return;

        if (active_ == Mode::Preview && rotation_.currentData().toInt() == AutoRotation)
            showFrame();
    }

    int captureRotation() const
    {
        const int manual = rotation_.currentData().toInt();
        if (manual != AutoRotation)
            return manual;

        // A turn of the handset is seen in the opposite sense by the front camera.
        const bool front = camera_.currentData().toString() == QStringLiteral("front");
        return (540 + (front ? -deviceRotation_ : deviceRotation_)) % 360;
    }

    void requestStop()
    {
        if (stopTimer_.isActive())
            return;
        process_.terminate();
        stopTimer_.start(18000);
        updateButtons();
    }

    void transition(Mode mode)
    {
        if (process_.state() != QProcess::NotRunning) {
            next_ = mode;
            requestStop();
        } else {
            start(mode);
        }
    }

    void start(Mode mode)
    {
        active_ = mode;
        remainder_.clear();
        stderr_.clear();
        const auto rotation = QString::number(mode == Mode::Preview ? 0 : captureRotation());
        QStringList options{QStringLiteral("--camera"), camera_.currentData().toString(),
                            QStringLiteral("--rotate"), rotation};
        if (mode != Mode::Preview && mirror_.isChecked())
            options << QStringLiteral("--mirror");

        QStringList args;
        if (mode == Mode::Preview) {
            args << QStringLiteral("preview");
        } else {
            const bool photo = mode == Mode::Photo;
            const auto location = photo ? QStandardPaths::PicturesLocation : QStandardPaths::MoviesLocation;
            const QDir dir(QStandardPaths::writableLocation(location));
            if (!QDir().mkpath(dir.absolutePath())) {
                status_.setText(tr("Could not create the capture folder."));
                updateButtons();
                return;
            }
            output_ = dir.filePath(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"))
                                   + (photo ? QStringLiteral(".jpg") : QStringLiteral(".mp4")));
            args << (photo ? QStringLiteral("photo") : QStringLiteral("record")) << output_;
            if (!photo) {
                options << QStringLiteral("--preview");
                if (audio_.isChecked())
                    options << QStringLiteral("--audio");
            }
            status_.setText(photo ? tr("Taking photo…") : tr("Recording…"));
        }
        args += options;
        process_.start(QStringLiteral("/usr/libexec/xperia5-camera-capture"), args);
        updateButtons();
    }

    void handleExit(int code, QProcess::ExitStatus result)
    {
        stopTimer_.stop();
        if (closing_) {
            close();
            return;
        }
        const bool normal = result == QProcess::NormalExit && code == 0;
        if (active_ != Mode::Preview) {
            if (normal) {
                status_.setText(tr("Saved %1").arg(output_));
            } else {
                status_.setText(tr("Capture failed. %1").arg(QString::fromUtf8(stderr_).trimmed()));
            }
        }
        if (const auto mode = std::exchange(next_, std::nullopt)) {
            start(*mode);
        } else if (active_ != Mode::Preview) {
            start(Mode::Preview);
        } else if (!normal) {
            status_.setText(tr("Camera preview failed. %1").arg(QString::fromUtf8(stderr_).trimmed()));
        }
        updateButtons();
    }

    void updatePreview()
    {
        auto bytes = process_.readAllStandardOutput();
        if (active_ == Mode::Photo)
            return;
        remainder_.append(bytes);
        const qsizetype complete = remainder_.size() / FrameBytes * FrameBytes;
        if (!complete)
            return;
        const auto *lastFrame = reinterpret_cast<const uchar *>(remainder_.constData() + complete - FrameBytes);
        frame_ = QImage(lastFrame, PreviewWidth, PreviewHeight, QImage::Format_RGBX8888).copy();
        remainder_.remove(0, complete);
        showFrame();
    }

    void showFrame()
    {
        if (frame_.isNull())
            return;
        auto image = frame_;
        if (active_ == Mode::Preview) {
            image = image.transformed(QTransform().rotate(captureRotation()));
            if (mirror_.isChecked())
                image = image.flipped(Qt::Horizontal);
        }
        image_.setPixmap(QPixmap::fromImage(image).scaled(image_.size(), Qt::KeepAspectRatio,
                                                         Qt::SmoothTransformation));
    }

    void updateButtons()
    {
        const bool busy = stopTimer_.isActive();
        const bool capturing = process_.state() != QProcess::NotRunning && active_ != Mode::Preview;
        for (auto *setting : {static_cast<QWidget *>(&camera_), static_cast<QWidget *>(&rotation_),
                              static_cast<QWidget *>(&mirror_), static_cast<QWidget *>(&audio_)})
            setting->setEnabled(!busy && !capturing);
        photo_.setEnabled(!busy && !capturing);
        record_.setEnabled(!busy && (!capturing || active_ == Mode::Video));
        record_.setText(capturing && active_ == Mode::Video ? tr("Stop recording") : tr("Record"));
    }

    QLabel image_, status_;
    QComboBox camera_, rotation_;
    QCheckBox mirror_, audio_;
    QPushButton photo_, record_;
    QProcess process_;
    QTimer stopTimer_;
    QImage frame_;
    QByteArray remainder_, stderr_;
    QString output_;
    Mode active_ = Mode::Preview;
    std::optional<Mode> next_;
    int deviceRotation_ = 0;
    bool closing_ = false;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Xperia Camera"));
    app.setDesktopFileName(QStringLiteral("org.xperia5.Camera"));
    CameraWindow window;
    window.show();
    return app.exec();
}

#include "camera-window.moc"
