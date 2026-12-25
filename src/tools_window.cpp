#include "tools_window.hpp"
#include "ui_toolswindow.h"

#include "atari_system.hpp"

#include <QFont>
#include <QImage>
#include <QPixmap>
#include <QString>

#include <cstdio>

static QFont fixedFont() {
    QFont font("monospace");
    font.setStyleHint(QFont::Monospace);
    return font;
}

ToolsWindow::ToolsWindow(QWidget *parent) : QDialog(parent) {
    ui = new Ui::ToolsWindow;
    ui->setupUi(this);
    atari = 0;

    ui->ramText->setFont(fixedFont());
    ui->pcText->setFont(fixedFont());
    ui->tiaText->setFont(fixedFont());
    ui->registersLabel->setFont(fixedFont());

    connect(ui->debuggerButton, &QPushButton::clicked, this, [this]() {
        ui->pagesStack->setCurrentWidget(ui->debuggerPage);
    });
    connect(ui->stepCpuButton, &QPushButton::clicked, this, [this]() {
        stepCpu();
    });
    connect(ui->stepTiaButton, &QPushButton::clicked, this, [this]() {
        stepTia();
    });
    connect(ui->stepScanlineButton, &QPushButton::clicked, this, [this]() {
        stepScanline();
    });
    connect(ui->stepFrameButton, &QPushButton::clicked, this, [this]() {
        stepFrame();
    });
    ui->pagesStack->setCurrentWidget(ui->debuggerPage);
    setAtariSystem(0);
}

ToolsWindow::~ToolsWindow() {
    delete ui;
}

void ToolsWindow::setAtariSystem(AtariSystem *system) {
    atari = system;
    bool available = atari != 0;
    ui->atariDebugger->setVisible(available);
    ui->nesTodoLabel->setVisible(!available);
    if (available) {
        refresh();
    } else {
        ui->screenLabel->clear();
    }
}

void ToolsWindow::refresh() {
    if (atari == 0) {
        return;
    }
    updateRegisters();
    updateRam();
    updatePcSummary();
    updateTiaWrites();
    updateScreen();
}

void ToolsWindow::updateRegisters() {
    Cpu6507 &cpu = atari->getCpu();
    uint8_t p = cpu.getP();
    char text[256];
    snprintf(text, sizeof(text),
             "PC: %04X  S: %02X  P: %02X  (NV-BDIZC: %c%c%c%c%c%c%c%c)\n"
             "A:  %02X  X: %02X  Y: %02X",
             cpu.getPC(), cpu.getS(), p,
             (p & 0x80) ? 'N' : '-', (p & 0x40) ? 'V' : '-',
             (p & 0x20) ? '1' : '-', (p & 0x10) ? 'B' : '-',
             (p & 0x08) ? 'D' : '-', (p & 0x04) ? 'I' : '-',
             (p & 0x02) ? 'Z' : '-', (p & 0x01) ? 'C' : '-',
             cpu.getA(), cpu.getX(), cpu.getY());
    ui->registersLabel->setText(QString::fromLocal8Bit(text));
}

void ToolsWindow::updateRam() {
    Riot6532 &riot = atari->getRiot();
    QString text;
    for (int row = 0; row < 8; row++) {
        int base = row * 16;
        text += QString::asprintf("%04X:", 0x0080 + base);
        for (int col = 0; col < 16; col++) {
            text += QString::asprintf(" %02X", riot.readRam((uint8_t)(base + col)));
        }
        if (row < 7) {
            text += "\n";
        }
    }
    ui->ramText->setPlainText(text);
}

void ToolsWindow::updatePcSummary() {
    Cpu6507 &cpu = atari->getCpu();
    uint16_t pcLow = (uint16_t)(cpu.getPC() & 0x0FFF);
    uint16_t high = (uint16_t)(cpu.getPC() & 0x1000);
    QString text = "Last 15:\n";
    for (int i = 0; i < 31; i++) {
        if (i == 15) {
            text += "\nNext 16:\n";
        }
        uint16_t address = (uint16_t)((pcLow + i - 15) & 0x0FFF);
        uint8_t value = atari->peek((uint16_t)(high | address));
        if (i == 15) {
            text += ">";
        } else {
            text += " ";
        }
        text += QString::asprintf("%03X:%02X", address, value);
        if ((i % 8) == 7) {
            text += "\n";
        }
    }
    ui->pcText->setPlainText(text);
}

void ToolsWindow::updateTiaWrites() {
    Tia &tia = atari->getTia();
    QString text;
    for (int row = 0; row < 8; row++) {
        int base = row * 8;
        text += QString::asprintf("%02X:", base);
        for (int col = 0; col < 8; col++) {
            text += QString::asprintf(" %02X", tia.lastWritten[base + col]);
        }
        if (row < 7) {
            text += "\n";
        }
    }
    ui->tiaText->setPlainText(text);
}

void ToolsWindow::updateScreen() {
    int width = atari->getWidth();
    int height = atari->getHeight();
    QImage image(width, height, QImage::Format_RGB888);
    atari->renderFrame(image.bits(), image.bytesPerLine());
    QImage scaled = image.scaled(width * 2, height * 2,
                                 Qt::IgnoreAspectRatio, Qt::FastTransformation);
    ui->screenLabel->setPixmap(QPixmap::fromImage(scaled));
    ui->screenLabel->setFixedSize(scaled.size());
}

void ToolsWindow::stepCpu() {
    if (atari == 0) {
        return;
    }
    atari->stepCpu();
    refresh();
}

void ToolsWindow::stepTia() {
    if (atari == 0) {
        return;
    }
    atari->stepTia();
    refresh();
}

void ToolsWindow::stepScanline() {
    if (atari == 0) {
        return;
    }
    atari->stepScanline();
    refresh();
}

void ToolsWindow::stepFrame() {
    if (atari == 0) {
        return;
    }
    atari->stepFrame();
    refresh();
}
