#include <QApplication>
#include <QAudioFormat>
#include <QAudioSink>
#include <QFocusEvent>
#include <QImage>
#include <QKeyEvent>
#include <QMediaDevices>
#include <QPainter>
#include <QTimerEvent>
#include <QWidget>
#include <QElapsedTimer>

#include <cstdio>
#include <cstring>
#include <vector>

#include "apu_nes.hpp"
#include "cartridge.hpp"
#include "cpu6502.hpp"
#include "masterclock.hpp"
#include "nes_bus.hpp"
#include "nes_controller.hpp"
#include "oam_dma.hpp"
#include "ppu_nes.hpp"

static const uint32_t NES_PALETTE[64] = {
    0x7C7C7C, 0x0000FC, 0x0000BC, 0x4428BC, 0x940084, 0xA80020, 0xA81000, 0x881400,
    0x503000, 0x007800, 0x006800, 0x005800, 0x004058, 0x000000, 0x000000, 0x000000,
    0xBCBCBC, 0x0078F8, 0x0058F8, 0x6844FC, 0xD800CC, 0xE40058, 0xF83800, 0xE45C10,
    0xAC7C00, 0x00B800, 0x00A800, 0x00A844, 0x008888, 0x000000, 0x000000, 0x000000,
    0xF8F8F8, 0x3CBCFC, 0x6888FC, 0x9878F8, 0xF878F8, 0xF85898, 0xF87858, 0xFCA044,
    0xF8B800, 0xB8F818, 0x58D854, 0x58F898, 0x00E8D8, 0x787878, 0x000000, 0x000000,
    0xFCFCFC, 0xA4E4FC, 0xB8B8F8, 0xD8B8F8, 0xF8B8F8, 0xF8A4C0, 0xF0D0B0, 0xFCE0A8,
    0xF8D878, 0xD8F878, 0xB8F8B8, 0xB8F8D8, 0x00FCFC, 0xF8D8F8, 0x000000, 0x000000
};

class MainWindow : public QWidget {
public:
    MainWindow(Cartridge *newCartridge);
    ~MainWindow();

protected:
    void paintEvent(QPaintEvent *event);
    void keyPressEvent(QKeyEvent *event);
    void keyReleaseEvent(QKeyEvent *event);
    void focusOutEvent(QFocusEvent *event);
    void timerEvent(QTimerEvent *event);

private:
    Cartridge *cartridge;
    NesBus bus;
    Cpu6502 cpu;
    PpuNes ppu;
    OamDma dma;
    ApuNes apu;
    MasterClock clock;
    QImage image;
    QElapsedTimer elapsed;
    qint64 previousNs;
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
    void setupAudio();
    void flushAudio();
    void captureFrame();
    void setKey(int key, bool pressed);
    void releaseAllKeys();
};

MainWindow::MainWindow(Cartridge *newCartridge) {
    cartridge = newCartridge;
    audioSink = 0;
    audioDevice = 0;
    previousNs = 0;
    audioSampleRate = 48000;
    audioChannels = 1;
    timerId = 0;
    buttons = 0;
    pal = false;
    apuIrq = false;
    cartridgeIrq = false;
    image = QImage(256, 240, QImage::Format_RGB888);
    image.fill(qRgb(0, 0, 0));
    setFocusPolicy(Qt::StrongFocus);
    setWindowTitle(QString::fromLocal8Bit("MES Ultimate"));
    resize(768, 720);

    setup();
}

MainWindow::~MainWindow() {
    if (timerId != 0) {
        killTimer(timerId);
    }
    if (audioSink != 0) {
        audioSink->stop();
    }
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
    previousNs = 0;
    timerId = startTimer(1, Qt::PreciseTimer);
}

void MainWindow::captureFrame() {
    for (int y = 0; y < 240; y++) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < 256; x++) {
            uint8_t colorIndex = (uint8_t)(ppu.getPixelColor(x, y) & 0x3F);
            uint32_t rgb = NES_PALETTE[colorIndex];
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

void MainWindow::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    int width = this->width();
    int height = this->height();
    int scaleX = width / 256;
    int scaleY = height / 240;
    int scale = scaleX < scaleY ? scaleX : scaleY;
    if (scale < 1) {
        scale = 1;
    }
    int drawWidth = 256 * scale;
    int drawHeight = 240 * scale;
    QRect target((width - drawWidth) / 2, (height - drawHeight) / 2, drawWidth, drawHeight);
    painter.drawImage(target, image);
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (event->key() == Qt::Key_P) {
        if (!event->isAutoRepeat()) {
            pal = !pal;
            applyRegion();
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

void MainWindow::focusOutEvent(QFocusEvent *event) {
    (void)event;
    releaseAllKeys();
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
        update();
    }
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <rom.nes>\n", argv[0]);
        return 1;
    }
    Cartridge cartridge;
    if (!cartridge.loadFile(argv[1])) {
        fprintf(stderr, "Error loading ROM '%s': %s\n", argv[1], cartridge.getError());
        return 2;
    }
    MainWindow window(&cartridge);
    window.setWindowTitle(QString("MES Ultimate - %1").arg(QString::fromLocal8Bit(argv[1])));
    window.show();
    return app.exec();
}
