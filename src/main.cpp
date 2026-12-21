#include <QApplication>
#include <QAudioFormat>
#include <QAudioSink>
#include <QFileDialog>
#include <QFocusEvent>
#include <QImage>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMediaDevices>
#include <QMessageBox>
#include <QTimerEvent>
#include <QElapsedTimer>

#include <cstdio>
#include <cstring>
#include <vector>

#include "apu_nes.hpp"
#include "cartridge.hpp"
#include "cpu6502.hpp"
#include "masterclock.hpp"
#include "nes_bus.hpp"
#include "nes_palette.hpp"
#include "nes_controller.hpp"
#include "oam_dma.hpp"
#include "ppu_nes.hpp"
#include "settings_window.hpp"
#include "ui_mainwindow.h"
#include "video_widget.hpp"


class MainWindow : public QMainWindow {
public:
    MainWindow(Cartridge *newCartridge);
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
    Cartridge *cartridge;
    NesBus bus;
    Cpu6502 cpu;
    PpuNes ppu;
    OamDma dma;
    ApuNes apu;
    MasterClock clock;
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
    uint8_t buttons;
    bool pal;
    bool apuIrq;
    bool cartridgeIrq;

    void setup();
    void applyRegion();
    void setRegion(bool newPal);
    void setupAudio();
    void flushAudio();
    void captureFrame();
    void setKey(int key, bool pressed);
    void releaseAllKeys();
    void openSettings();
    void loadRomDialog();
};

MainWindow::MainWindow(Cartridge *newCartridge) {
    cartridge = newCartridge;
    settingsWindow = 0;
    audioSink = 0;
    audioDevice = 0;
    previousNs = 0;
    fpsFrameCount = 0;
    audioSampleRate = 48000;
    audioChannels = 1;
    timerId = 0;
    buttons = 0;
    pal = false;
    apuIrq = false;
    cartridgeIrq = false;
    image = QImage(256, 240, QImage::Format_RGB888);
    image.fill(qRgb(0, 0, 0));
    ui.setupUi(this);
    ui.videoWidget->setImage(image);
    ui.videoWidget->installEventFilter(this);
    connect(ui.actionLoadRom, &QAction::triggered, this, [this]() {
        loadRomDialog();
    });
    connect(ui.actionSettings, &QAction::triggered, this, [this]() {
        openSettings();
    });
    connect(ui.actionConsoleNes, &QAction::triggered, this, [this]() {
        ui.actionConsoleNes->setChecked(true);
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
}

bool MainWindow::loadRom(const QString &path) {
    QByteArray encoded = path.toLocal8Bit();
    if (!cartridge->loadFile(encoded.constData())) {
        fprintf(stderr, "Error loading ROM '%s': %s\n", encoded.constData(), cartridge->getError());
        return false;
    }
    bus.reset();
    apu.reset();
    cpu.reset();
    ppu.reset();
    ppu.setMirroring(cartridge->getMirroring());
    releaseAllKeys();
    image.fill(qRgb(0, 0, 0));
    ui.videoWidget->setImage(image);
    previousNs = elapsed.nsecsElapsed();
    fpsTimer.restart();
    fpsFrameCount = 0;
    update();
    return true;
}

void MainWindow::loadRomDialog() {
    QString path = QFileDialog::getOpenFileName(this, QString("Load ROM"), QString(),
                                                QString("NES ROMs (*.nes);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (!loadRom(path)) {
        QMessageBox::warning(this, "Load ROM",
                             QString("Error loading ROM:\n%1").arg(QString::fromLocal8Bit(cartridge->getError())));
    }
}

void MainWindow::openSettings() {
    if (settingsWindow == 0) {
        settingsWindow = new SettingsWindow(this);
        settingsWindow->setRegionChangedCallback([](void *ctx, bool pal) {
            static_cast<MainWindow *>(ctx)->setRegion(pal);
        }, this);
        settingsWindow->setPal(pal);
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
    while ((count = apu.readSamples(chunk, 1024)) > 0) {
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
        qint64 written = audioDevice->write((const char *)stereo, (qint64)(n * 4));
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

void MainWindow::applyRegion() {
    ppu.setPal(pal);
    apu.setPal(pal);
    ppu.setDivider(pal ? 5 : 4);
    cpu.setDivider(pal ? 16 : 12);
    dma.setDivider(pal ? 16 : 12);
    apu.setDivider(pal ? 16 : 12);
    cartridge->setDivider(pal ? 16 : 12);
}

void MainWindow::setRegion(bool newPal) {
    pal = newPal;
    applyRegion();
    if (settingsWindow != 0) {
        settingsWindow->setPal(pal);
    }
}

void MainWindow::setup() {
    setupAudio();
    cpu.setBus(&bus);
    cpu.setDecimalEnabled(false);
    apu.setSampleRate(audioSampleRate);
    applyRegion();
    bus.setPpu(&ppu);
    bus.setApu(&apu);
    bus.setOamDma(&dma);
    bus.setCartridgeBus(cartridge);
    dma.setApu(&apu);
    dma.setBus(&bus);
    dma.setCpu(&cpu);
    dma.setPpu(&ppu);
    ppu.setPpuBus(cartridge->getPpuBus());
    ppu.setMirroring(cartridge->getMirroring());
    cartridge->setPpu(&ppu);
    cartridge->setCpu(&cpu);
    clock.addHardware(&cpu);
    clock.addHardware(&ppu);
    clock.addHardware(&apu);
    clock.addHardware(&dma);
    clock.addHardware(cartridge);
    ppu.setNmiCallback([](void *ctx, bool asserted) {
        static_cast<Cpu6502 *>(ctx)->setNmi(asserted);
    }, &cpu);
    apu.setIrqCallback([](void *ctx, bool asserted) {
        MainWindow *window = static_cast<MainWindow *>(ctx);
        window->apuIrq = asserted;
        window->cpu.setIrq(window->apuIrq || window->cartridgeIrq);
    }, this);
    cartridge->setIrqCallback([](void *ctx, bool asserted) {
        MainWindow *window = static_cast<MainWindow *>(ctx);
        window->cartridgeIrq = asserted;
        window->cpu.setIrq(window->apuIrq || window->cartridgeIrq);
    }, this);
    apu.setExpansionAudioCallback([](void *ctx) {
        return static_cast<Cartridge *>(ctx)->getExpansionAudioMix();
    }, cartridge);
    bus.setControllerButtons(0, 0);
    bus.setControllerButtons(1, 0);
    cpu.reset();
    elapsed.start();
    fpsTimer.start();
    previousNs = 0;
    fpsFrameCount = 0;
    timerId = startTimer(1, Qt::PreciseTimer);
}

void MainWindow::captureFrame() {
    NesPaletteRegion region = ppu.isPal() ? NES_PALETTE_PAL : NES_PALETTE_NTSC;
    uint8_t emphasis = (uint8_t)((ppu.getMask() >> 5) & 0x07);
    for (int y = 0; y < 240; y++) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < 256; x++) {
            uint8_t colorIndex = (uint8_t)(ppu.getPixelColor(x, y) & 0x3F);
            uint32_t rgb = nesPaletteColor(region, colorIndex, emphasis);
            line[x * 3 + 0] = (uchar)((rgb >> 16) & 0xFF);
            line[x * 3 + 1] = (uchar)((rgb >> 8) & 0xFF);
            line[x * 3 + 2] = (uchar)(rgb & 0xFF);
        }
    }
}

static uint8_t keyToButton(int key) {
    switch (key) {
    case Qt::Key_Z:
        return CONTROLLER_A;
    case Qt::Key_X:
        return CONTROLLER_B;
    case Qt::Key_Shift:
        return CONTROLLER_SELECT;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return CONTROLLER_START;
    case Qt::Key_Up:
        return CONTROLLER_UP;
    case Qt::Key_Down:
        return CONTROLLER_DOWN;
    case Qt::Key_Left:
        return CONTROLLER_LEFT;
    case Qt::Key_Right:
        return CONTROLLER_RIGHT;
    default:
        return 0;
    }
}

void MainWindow::setKey(int key, bool pressed) {
    uint8_t bit = keyToButton(key);
    if (bit == 0) {
        return;
    }
    if (pressed) {
        buttons = (uint8_t)(buttons | bit);
    } else {
        buttons = (uint8_t)(buttons & (uint8_t)~bit);
    }
    bus.setControllerButtons(0, buttons);
}

void MainWindow::releaseAllKeys() {
    buttons = 0;
    bus.setControllerButtons(0, 0);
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
    if (event->key() == Qt::Key_P) {
        if (!event->isAutoRepeat()) {
            setRegion(!pal);
            fprintf(stderr, "Video region: %s\n", pal ? "PAL" : "NTSC");
        }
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
    qint64 currentNs = elapsed.nsecsElapsed();
    qint64 nanoseconds = currentNs - previousNs;
    previousNs = currentNs;
    if (nanoseconds <= 0) {
        return;
    }
    // One NTSC master clock is about 21.477272 MHz and one PAL master clock
    // is about 26.601712 MHz; each loop iteration below advances one complete
    // master clock cycle (leading + falling edge).
    int64_t masterRate = pal ? 26601712LL : 21477272LL;
    int64_t frameMasterCycles = pal ? 531960LL : 357368LL;
    qint64 masterCycles = (nanoseconds * masterRate) / 1000000000LL;
    const qint64 maxCatchUp = frameMasterCycles * 3;
    if (masterCycles > maxCatchUp) {
        masterCycles = maxCatchUp;
    }
    bool frameUpdated = false;
    for (qint64 i = 0; i < masterCycles; i++) {
        clock.clock();
        clock.clock();
        if (ppu.isFrameReady()) {
            ppu.clearFrameReady();
            captureFrame();
            frameUpdated = true;
        }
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
    Cartridge cartridge;
    MainWindow window(&cartridge);
    if (argc >= 2) {
        if (!window.loadRom(QString::fromLocal8Bit(argv[1]))) {
            return 2;
        }
    }
    window.show();
    return app.exec();
}
