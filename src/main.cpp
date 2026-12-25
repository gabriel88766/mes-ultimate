#include <QApplication>
#include <QAudioFormat>
#include <QAudioSink>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QImage>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMediaDevices>
#include <QMessageBox>
#include <QTimerEvent>

#include <cstdio>
#include <vector>

#include "atari_system.hpp"
#include "emulator.hpp"
#include "nes_system.hpp"
#include "settings_window.hpp"
#include "tools_window.hpp"
#include "ui_mainwindow.h"
#include "video_widget.hpp"


enum ConsoleId {
    CONSOLE_NES,
    CONSOLE_ATARI_2600
};

class MainWindow : public QMainWindow {
public:
    MainWindow();
    ~MainWindow();
    bool loadRom(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event);
    void keyPressEvent(QKeyEvent *event);
    void keyReleaseEvent(QKeyEvent *event);
    void timerEvent(QTimerEvent *event);

private:
    Ui::MainWindow ui;
    SettingsWindow *settingsWindow;
    ToolsWindow *toolsWindow;
    Emulator *emulator;
    QImage image;
    QElapsedTimer elapsed;
    QElapsedTimer fpsTimer;
    qint64 previousNs;
    int fpsFrameCount;
    QAudioSink *audioSink;
    QIODevice *audioDevice;
    std::vector<int16_t> audioBacklog;
    int audioSampleRate;
    int audioChannels;
    int timerId;
    ConsoleId activeConsole;

    void setup();
    void selectConsole(ConsoleId id);
    void setupAudio();
    void flushAudio();
    void captureFrame();
    void setKey(int key, bool pressed);
    void releaseAllKeys();
    void openSettings();
    void openTools();
    void resetEmulator();
    void updateToolsWindow();
    void loadRomDialog();
    void resizeImage();
};

MainWindow::MainWindow() {
    settingsWindow = 0;
    toolsWindow = 0;
    emulator = 0;
    audioSink = 0;
    audioDevice = 0;
    previousNs = 0;
    fpsFrameCount = 0;
    audioSampleRate = 48000;
    audioChannels = 1;
    timerId = 0;
    activeConsole = CONSOLE_NES;
    ui.setupUi(this);
    ui.videoWidget->installEventFilter(this);
    connect(ui.actionLoadRom, &QAction::triggered, this, [this]() {
        loadRomDialog();
    });
    connect(ui.actionSettings, &QAction::triggered, this, [this]() {
        openSettings();
    });
    connect(ui.actionDebugger, &QAction::triggered, this, [this]() {
        openTools();
    });
    connect(ui.actionReset, &QAction::triggered, this, [this]() {
        resetEmulator();
    });
    connect(ui.actionConsoleNes, &QAction::triggered, this, [this]() {
        selectConsole(CONSOLE_NES);
    });
    connect(ui.actionConsoleAtari2600, &QAction::triggered, this, [this]() {
        selectConsole(CONSOLE_ATARI_2600);
    });
    setWindowTitle(QString::fromLocal8Bit("MES Ultimate"));

    setup();
    ui.videoWidget->setFocus();
}

MainWindow::~MainWindow() {
    if (timerId != 0) {
        killTimer(timerId);
    }
    if (audioSink != 0) {
        audioSink->stop();
    }
    delete emulator;
}

bool MainWindow::loadRom(const QString &path) {
    QByteArray encoded = path.toLocal8Bit();
    if (emulator == 0 || !emulator->loadRom(encoded.constData())) {
        fprintf(stderr, "Error loading ROM '%s': %s\n", encoded.constData(),
                emulator != 0 ? emulator->getError() : "No emulator");
        return false;
    }
    releaseAllKeys();
    resizeImage();
    updateToolsWindow();
    previousNs = elapsed.nsecsElapsed();
    fpsTimer.restart();
    fpsFrameCount = 0;
    update();
    return true;
}

void MainWindow::loadRomDialog() {
    QString path = QFileDialog::getOpenFileName(this, QString("Load ROM"), QString(),
                                                QString("ROM files (*);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (!loadRom(path)) {
        QMessageBox::warning(this, "Load ROM",
                             QString("Error loading ROM:\n%1").arg(QString::fromLocal8Bit(emulator->getError())));
    }
}

void MainWindow::updateToolsWindow() {
    if (toolsWindow == 0) {
        return;
    }
    AtariSystem *atari = 0;
    if (emulator != 0 && activeConsole == CONSOLE_ATARI_2600) {
        atari = static_cast<AtariSystem *>(emulator);
    }
    toolsWindow->setAtariSystem(atari);
}

void MainWindow::openTools() {
    if (toolsWindow == 0) {
        toolsWindow = new ToolsWindow(this);
    }
    updateToolsWindow();
    toolsWindow->show();
    toolsWindow->raise();
    toolsWindow->activateWindow();
}

void MainWindow::resetEmulator() {
    if (emulator == 0) {
        return;
    }
    releaseAllKeys();
    emulator->reset();
    audioBacklog.clear();
    resizeImage();
    updateToolsWindow();
    previousNs = elapsed.nsecsElapsed();
    fpsTimer.restart();
    fpsFrameCount = 0;
    update();
}

void MainWindow::openSettings() {
    if (settingsWindow == 0) {
        settingsWindow = new SettingsWindow(this);
        settingsWindow->setRegionChangedCallback([](void *ctx, bool pal) {
            MainWindow *window = static_cast<MainWindow *>(ctx);
            if (window->emulator != 0) {
                window->emulator->setPal(pal);
                if (window->image.width() != window->emulator->getWidth() ||
                    window->image.height() != window->emulator->getHeight()) {
                    window->resizeImage();
                }
                window->updateToolsWindow();
            }
        }, this);
        settingsWindow->setPal(emulator != 0 && emulator->isPal());
    }
    settingsWindow->show();
    settingsWindow->raise();
    settingsWindow->activateWindow();
}

void MainWindow::setupAudio() {
    QAudioFormat format;
    format.setSampleFormat(QAudioFormat::Int16);
    format.setChannelCount(1);
    format.setSampleRate(48000);
    QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        fprintf(stderr, "Audio output unavailable, running without sound\n");
        return;
    }
    if (!device.isFormatSupported(format)) {
        QAudioFormat preferred = device.preferredFormat();
        if (preferred.sampleFormat() == QAudioFormat::Int16 &&
            preferred.channelCount() >= 1 && preferred.channelCount() <= 2 &&
            preferred.sampleRate() >= 8000 && preferred.sampleRate() <= 192000) {
            format = preferred;
        } else {
            format.setChannelCount(2);
            if (!device.isFormatSupported(format)) {
                fprintf(stderr, "Audio format %d Hz mono/stereo S16 unavailable, running without sound\n",
                        audioSampleRate);
                return;
            }
        }
    }
    audioSampleRate = format.sampleRate();
    audioChannels = format.channelCount();
    audioSink = new QAudioSink(device, format, this);
    int frameBytes = audioChannels * 2;
    // Keep at least 2048 frames buffered: audio backends may only release
    // small processing quanta (commonly 1024 frames), and a shorter device
    // buffer underruns and halves throughput in that case.
    int bufferFrames = audioSampleRate / 20;
    if (bufferFrames < 2048) {
        bufferFrames = 2048;
    }
    int bufferBytes = bufferFrames * frameBytes;
    audioSink->setBufferSize(bufferBytes);
    audioDevice = audioSink->start();
    if (audioDevice == 0) {
        fprintf(stderr, "Unable to start audio output\n");
        delete audioSink;
        audioSink = 0;
        return;
    }
}

void MainWindow::flushAudio() {
    int16_t chunk[1024];
    int count;
    while (emulator != 0 && (count = emulator->readSamples(chunk, 1024)) > 0) {
        audioBacklog.insert(audioBacklog.end(), chunk, chunk + count);
    }
    if (audioSink == 0 || audioDevice == 0) {
        audioBacklog.clear();
        return;
    }
    size_t maxBacklog = (size_t)(audioSampleRate * 20 / 1000);
    if (audioBacklog.size() > maxBacklog) {
        size_t drop = audioBacklog.size() - maxBacklog;
        audioBacklog.erase(audioBacklog.begin(), audioBacklog.begin() + (long)drop);
    }
    int frameBytes = audioChannels * 2;
    size_t freeFrames = (size_t)(audioSink->bytesFree() / frameBytes);
    if (freeFrames > audioBacklog.size()) {
        freeFrames = audioBacklog.size();
    }
    if (audioChannels == 1) {
        while (freeFrames > 0 && !audioBacklog.empty()) {
            size_t n = freeFrames;
            if (n > audioBacklog.size()) {
                n = audioBacklog.size();
            }
            qint64 written = audioDevice->write((const char *)&audioBacklog[0],
                                                (qint64)(n * 2));
            if (written <= 0) {
                break;
            }
            size_t done = (size_t)(written / 2);
            if (done > n) {
                done = n;
            }
            if (done > audioBacklog.size()) {
                done = audioBacklog.size();
            }
            if (done == 0) {
                break;
            }
            audioBacklog.erase(audioBacklog.begin(), audioBacklog.begin() + (long)done);
            freeFrames -= done;
        }
        return;
    }
    int16_t stereo[1024];
    while (freeFrames > 0 && !audioBacklog.empty()) {
        size_t n = freeFrames;
        if (n > 512) {
            n = 512;
        }
        if (n > audioBacklog.size()) {
            n = audioBacklog.size();
        }
        for (size_t i = 0; i < n; i++) {
            stereo[i * 2] = audioBacklog[i];
            stereo[i * 2 + 1] = audioBacklog[i];
        }
        qint64 written = audioDevice->write((const char *)&stereo, (qint64)(n * 4));
        if (written <= 0) {
            break;
        }
        size_t done = (size_t)(written / 4);
        if (done > n) {
            done = n;
        }
        if (done == 0) {
            break;
        }
        if (done > audioBacklog.size()) {
            done = audioBacklog.size();
        }
        audioBacklog.erase(audioBacklog.begin(), audioBacklog.begin() + (long)done);
        freeFrames -= done;
    }
}

void MainWindow::resizeImage() {
    if (emulator == 0) {
        return;
    }
    if (image.width() != emulator->getWidth() || image.height() != emulator->getHeight()) {
        image = QImage(emulator->getWidth(), emulator->getHeight(), QImage::Format_RGB888);
    }
    image.fill(qRgb(0, 0, 0));
    ui.videoWidget->setImage(image);
}

void MainWindow::selectConsole(ConsoleId id) {
    if (emulator != 0 && activeConsole == id) {
        ui.actionConsoleNes->setChecked(id == CONSOLE_NES);
        ui.actionConsoleAtari2600->setChecked(id == CONSOLE_ATARI_2600);
        return;
    }
    Emulator *newEmulator = 0;
    QString title;
    switch (id) {
    case CONSOLE_NES:
        newEmulator = new NesSystem();
        title = QString::fromLocal8Bit("Select Console: NES");
        break;
    case CONSOLE_ATARI_2600:
        newEmulator = new AtariSystem();
        title = QString::fromLocal8Bit("Select Console: Atari 2600");
        break;
    default:
        return;
    }
    bool pal = emulator != 0 && emulator->isPal();
    releaseAllKeys();
    if (toolsWindow != 0) {
        toolsWindow->setAtariSystem(0);
    }
    if (emulator != 0) {
        delete emulator;
    }
    emulator = newEmulator;
    emulator->setSampleRate(audioSampleRate);
    emulator->setPal(pal);
    activeConsole = id;
    updateToolsWindow();
    audioBacklog.clear();
    ui.actionConsoleNes->setChecked(id == CONSOLE_NES);
    ui.actionConsoleAtari2600->setChecked(id == CONSOLE_ATARI_2600);
    ui.menuSelectConsole->setTitle(title);
    resizeImage();
    if (settingsWindow != 0) {
        settingsWindow->setPal(emulator->isPal());
    }
    previousNs = elapsed.nsecsElapsed();
    fpsTimer.restart();
    fpsFrameCount = 0;
    update();
}

void MainWindow::setup() {
    setupAudio();
    selectConsole(CONSOLE_NES);
    elapsed.start();
    fpsTimer.start();
    previousNs = 0;
    fpsFrameCount = 0;
    timerId = startTimer(1, Qt::PreciseTimer);
}

void MainWindow::captureFrame() {
    if (emulator == 0 || image.isNull()) {
        return;
    }
    emulator->renderFrame(image.bits(), image.bytesPerLine());
}

static int keyToButton(int key) {
    switch (key) {
    case Qt::Key_Z:
        return EMU_BUTTON_A;
    case Qt::Key_X:
        return EMU_BUTTON_B;
    case Qt::Key_Shift:
        return EMU_BUTTON_SELECT;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return EMU_BUTTON_START;
    case Qt::Key_Up:
        return EMU_BUTTON_UP;
    case Qt::Key_Down:
        return EMU_BUTTON_DOWN;
    case Qt::Key_Left:
        return EMU_BUTTON_LEFT;
    case Qt::Key_Right:
        return EMU_BUTTON_RIGHT;
    default:
        return -1;
    }
}

void MainWindow::setKey(int key, bool pressed) {
    int button = keyToButton(key);
    if (button < 0 || emulator == 0) {
        return;
    }
    emulator->setButton((EmulatorButton)button, pressed);
}

void MainWindow::releaseAllKeys() {
    if (emulator != 0) {
        emulator->releaseInput();
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == ui.videoWidget) {
        if (event->type() == QEvent::KeyPress) {
            keyPressEvent(static_cast<QKeyEvent *>(event));
            return true;
        }
        if (event->type() == QEvent::KeyRelease) {
            keyReleaseEvent(static_cast<QKeyEvent *>(event));
            return true;
        }
        if (event->type() == QEvent::FocusOut) {
            releaseAllKeys();
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (!event->isAutoRepeat()) {
        setKey(event->key(), true);
    }
}

void MainWindow::keyReleaseEvent(QKeyEvent *event) {
    if (!event->isAutoRepeat()) {
        setKey(event->key(), false);
    }
}

void MainWindow::timerEvent(QTimerEvent *event) {
    if (event->timerId() != timerId) {
        QWidget::timerEvent(event);
        return;
    }
    if (emulator == 0) {
        return;
    }
    qint64 currentNs = elapsed.nsecsElapsed();
    if (toolsWindow != 0 && toolsWindow->isVisible()) {
        previousNs = currentNs;
        return;
    }
    qint64 nanoseconds = currentNs - previousNs;
    previousNs = currentNs;
    if (nanoseconds <= 0) {
        return;
    }
    bool frameUpdated = false;
    if (emulator->usesMasterClock()) {
        int64_t masterRate = emulator->getMasterClockRate();
        int64_t frameMasterCycles = emulator->getFrameMasterCycles();
        qint64 masterCycles = (nanoseconds * masterRate) / 1000000000LL;
        const qint64 maxCatchUp = frameMasterCycles * 3;
        if (masterCycles > maxCatchUp) {
            masterCycles = maxCatchUp;
        }
        for (qint64 i = 0; i < masterCycles; i++) {
            emulator->clockMasterCycle();
            if (emulator->isFrameReady()) {
                emulator->clearFrameReady();
                captureFrame();
                frameUpdated = true;
            }
        }
    } else if (emulator->runFrame()) {
        captureFrame();
        frameUpdated = true;
    }
    flushAudio();
    if (frameUpdated) {
        ui.videoWidget->setImage(image);
        fpsFrameCount++;
        qint64 fpsElapsed = fpsTimer.elapsed();
        if (fpsElapsed >= 500) {
            double fps = (double)fpsFrameCount * 1000.0 / (double)fpsElapsed;
            setWindowTitle(QString("MES Ultimate - %1 FPS").arg(fps, 0, 'f', 1));
            fpsFrameCount = 0;
            fpsTimer.restart();
        }
    }
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    MainWindow window;
    window.show();
    return app.exec();
}
