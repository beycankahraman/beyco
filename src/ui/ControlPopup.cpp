// SPDX-License-Identifier: MIT
#include "ui/ControlPopup.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QEvent>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QScreen>
#include <QVBoxLayout>
#include <algorithm>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace beyco {

ControlPopup::ControlPopup(QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("BeycoControlPopup"));
    setWindowTitle(QStringLiteral("Beyco Controls"));
#ifdef _WIN32
    // Qt::Popup guarantees click-outside dismissal on Windows even when clicking the
    // taskbar, desktop, or another app (whereas Qt::Tool fails to deactivate if Windows
    // blocks SetForegroundWindow for a background tray-triggered process).
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
#else
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
#endif
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedWidth(456);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(6, 6, 6, 6);

    auto* card = new QWidget(this);
    card->setObjectName(QStringLiteral("card"));
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    // Subtle header row: BEYCO on left, version badge on right
    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 2);
    auto* header = new QLabel(QStringLiteral("BEYCO"), card);
    header->setObjectName(QStringLiteral("brandHeader"));
    auto* verLabel = new QLabel(QStringLiteral("v%1").arg(QApplication::applicationVersion()), card);
    verLabel->setObjectName(QStringLiteral("versionLabel"));
    verLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerRow->addWidget(header);
    headerRow->addStretch(1);
    headerRow->addWidget(verLabel);
    layout->addLayout(headerRow);

    // Optional permission notice banner (hidden unless audio-record is denied in Snap)
    m_permBanner = new QLabel(
        QStringLiteral("Audio permission disabled: enable Settings → Apps → Beyco → Audio Record."),
        card);
    m_permBanner->setObjectName(QStringLiteral("permBanner"));
    m_permBanner->setWordWrap(true);
    m_permBanner->setVisible(false);
    layout->addWidget(m_permBanner);

    // 6 selector rows with left/right arrows (hold-to-repeat enabled on Style, Bar Count, Opacity!)
    m_styleRow = createStepRow(QStringLiteral("Style"), card, true, 160);
    m_barRow = createStepRow(QStringLiteral("Bar Count"), card, true, 75);
    m_opacityRow = createStepRow(QStringLiteral("Opacity"), card, true, 85);
    m_audioRow = createStepRow(QStringLiteral("Audio Output"), card, false);
    m_screenRow = createStepRow(QStringLiteral("Display"), card, false);
    m_modeRow = createStepRow(QStringLiteral("Mode"), card, false);

    layout->addWidget(m_styleRow.prevBtn->parentWidget());
    layout->addWidget(m_barRow.prevBtn->parentWidget());
    layout->addWidget(m_opacityRow.prevBtn->parentWidget());
    layout->addWidget(m_audioRow.prevBtn->parentWidget());
    layout->addWidget(m_screenRow.prevBtn->parentWidget());
    layout->addWidget(m_modeRow.prevBtn->parentWidget());

    m_bridgeHint = new QLabel(
        QStringLiteral("Enable GNOME extension (beyco-desktop-bridge) to unlock Wallpaper mode."),
        card);
    m_bridgeHint->setObjectName(QStringLiteral("bridgeHint"));
    m_bridgeHint->setWordWrap(true);
    m_bridgeHint->setVisible(false);
    layout->addWidget(m_bridgeHint);

    // Divider
    auto* divider = new QWidget(card);
    divider->setFixedHeight(1);
    divider->setObjectName(QStringLiteral("divider"));
    layout->addWidget(divider);

    // 6th item: Quit application button
    auto* quitBtn = new QPushButton(QStringLiteral("Quit Beyco"), card);
    quitBtn->setObjectName(QStringLiteral("quitBtn"));
    quitBtn->setCursor(Qt::PointingHandCursor);
    layout->addWidget(quitBtn);

    outer->addWidget(card);

    // Connections
    connect(m_styleRow.prevBtn, &QPushButton::clicked, this, [this]() { emit styleStep(-1); });
    connect(m_styleRow.nextBtn, &QPushButton::clicked, this, [this]() { emit styleStep(+1); });
    connect(m_barRow.prevBtn, &QPushButton::clicked, this, [this]() { emit barCountStep(-1); });
    connect(m_barRow.nextBtn, &QPushButton::clicked, this, [this]() { emit barCountStep(+1); });
    connect(m_opacityRow.prevBtn, &QPushButton::clicked, this, [this]() { emit opacityStep(-5); });
    connect(m_opacityRow.nextBtn, &QPushButton::clicked, this, [this]() { emit opacityStep(+5); });
    connect(m_audioRow.prevBtn, &QPushButton::clicked, this, [this]() { emit audioDeviceStep(-1); });
    connect(m_audioRow.nextBtn, &QPushButton::clicked, this, [this]() { emit audioDeviceStep(+1); });
    connect(m_screenRow.prevBtn, &QPushButton::clicked, this, [this]() { emit screenStep(-1); });
    connect(m_screenRow.nextBtn, &QPushButton::clicked, this, [this]() { emit screenStep(+1); });
    connect(m_modeRow.prevBtn, &QPushButton::clicked, this, &ControlPopup::modeToggled);
    connect(m_modeRow.nextBtn, &QPushButton::clicked, this, &ControlPopup::modeToggled);
    connect(quitBtn, &QPushButton::clicked, this, &ControlPopup::quitRequested);

    setStyleSheet(QStringLiteral(R"(
        #card {
            background-color: rgba(15, 23, 42, 240);
            border: 1px solid rgba(56, 189, 248, 95);
            border-radius: 12px;
        }
        #brandHeader {
            color: #38bdf8;
            font-size: 11px;
            font-weight: 700;
            letter-spacing: 2px;
        }
        #versionLabel {
            color: #64748b;
            font-size: 10px;
            font-weight: 600;
        }
        #permBanner {
            background-color: rgba(217, 119, 6, 50);
            border: 1px solid rgba(251, 191, 36, 140);
            border-radius: 6px;
            color: #fde68a;
            font-size: 11px;
            padding: 6px 8px;
        }
        #bridgeHint {
            background-color: rgba(14, 116, 144, 45);
            border: 1px solid rgba(56, 189, 248, 95);
            border-radius: 6px;
            color: #bae6fd;
            font-size: 10.5px;
            padding: 5px 8px;
        }
        #rowTitle {
            color: #94a3b8;
            font-size: 12px;
            font-weight: 600;
            min-width: 96px;
            max-width: 96px;
        }
        #rowValue {
            color: #f1f5f9;
            font-size: 12px;
            font-weight: 600;
            padding: 0 4px;
        }
        QPushButton#arrowBtn {
            background-color: rgba(30, 41, 59, 220);
            color: #e2e8f0;
            border: 1px solid rgba(148, 163, 184, 70);
            border-radius: 6px;
            font-size: 12px;
            font-weight: 700;
            min-width: 28px;
            max-width: 28px;
            min-height: 26px;
            max-height: 26px;
        }
        QPushButton#arrowBtn:hover {
            background-color: rgba(14, 116, 144, 220);
            border-color: #38bdf8;
            color: #ffffff;
        }
        QPushButton#arrowBtn:pressed {
            background-color: rgba(8, 145, 178, 255);
        }
        #divider {
            background-color: rgba(148, 163, 184, 55);
            margin: 2px 0;
        }
        QPushButton#quitBtn {
            background-color: rgba(190, 18, 60, 165);
            color: #fff1f2;
            border: 1px solid rgba(251, 113, 133, 120);
            border-radius: 8px;
            font-size: 12px;
            font-weight: 700;
            padding: 7px 10px;
        }
        QPushButton#quitBtn:hover {
            background-color: rgba(225, 29, 72, 230);
            border-color: #fda4af;
        }
    )"));
}

ControlPopup::StepRow ControlPopup::createStepRow(const QString& title, QWidget* container,
                                                  bool autoRepeat, int repeatIntervalMs) {
    auto* rowWidget = new QWidget(container);
    auto* rowLayout = new QHBoxLayout(rowWidget);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(6);

    auto* titleLbl = new QLabel(title, rowWidget);
    titleLbl->setObjectName(QStringLiteral("rowTitle"));
    titleLbl->setFixedWidth(96);

    auto* prevBtn = new QPushButton(QStringLiteral("◀"), rowWidget);
    prevBtn->setObjectName(QStringLiteral("arrowBtn"));
    prevBtn->setCursor(Qt::PointingHandCursor);
    prevBtn->setFocusPolicy(Qt::NoFocus);

    auto* valLbl = new QLabel(QStringLiteral("-"), rowWidget);
    valLbl->setObjectName(QStringLiteral("rowValue"));
    valLbl->setAlignment(Qt::AlignCenter);
    valLbl->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* nextBtn = new QPushButton(QStringLiteral("▶"), rowWidget);
    nextBtn->setObjectName(QStringLiteral("arrowBtn"));
    nextBtn->setCursor(Qt::PointingHandCursor);
    nextBtn->setFocusPolicy(Qt::NoFocus);

    if (autoRepeat) {
        prevBtn->setAutoRepeat(true);
        prevBtn->setAutoRepeatDelay(350);
        prevBtn->setAutoRepeatInterval(repeatIntervalMs);
        nextBtn->setAutoRepeat(true);
        nextBtn->setAutoRepeatDelay(350);
        nextBtn->setAutoRepeatInterval(repeatIntervalMs);
    }

    rowLayout->addWidget(titleLbl);
    rowLayout->addWidget(prevBtn);
    rowLayout->addWidget(valLbl, 1);
    rowLayout->addWidget(nextBtn);

    return {valLbl, prevBtn, nextBtn};
}

void ControlPopup::updateStyleText(const QString& text) {
    const QFontMetrics fm(m_styleRow.valueLabel->font());
    m_styleRow.valueLabel->setText(fm.elidedText(text, Qt::ElideRight, 232));
    m_styleRow.valueLabel->setToolTip(text);
}

void ControlPopup::updateBarCountText(int barCount) {
    m_barRow.valueLabel->setText(QStringLiteral("%1 Bars").arg(barCount));
}

void ControlPopup::updateOpacityText(int opacityPercent) {
    m_opacityRow.valueLabel->setText(QStringLiteral("%1%").arg(opacityPercent));
}

void ControlPopup::updateAudioDeviceText(const QString& deviceName, bool permissionError) {
    const QFontMetrics fm(m_audioRow.valueLabel->font());
    m_audioRow.valueLabel->setText(fm.elidedText(deviceName, Qt::ElideRight, 232));
    m_audioRow.valueLabel->setToolTip(deviceName);
    m_permBanner->setVisible(permissionError);
    adjustSize();
}

void ControlPopup::updateScreenText(const QString& screenName) {
    const QFontMetrics fm(m_screenRow.valueLabel->font());
    m_screenRow.valueLabel->setText(fm.elidedText(screenName, Qt::ElideRight, 232));
    m_screenRow.valueLabel->setToolTip(screenName);
}

void ControlPopup::updateModeText(bool wallpaperMode, bool bridgeAvailable) {
    if (bridgeAvailable) {
#ifdef _WIN32
        const QString wpLabel = QStringLiteral("Wallpaper (Windows)");
#else
        const QString wpLabel = QStringLiteral("Wallpaper (GNOME)");
#endif
        m_modeRow.valueLabel->setText(wallpaperMode ? wpLabel : QStringLiteral("Desktop Window"));
        m_bridgeHint->setVisible(false);
    } else {
        m_modeRow.valueLabel->setText(QStringLiteral("Desktop Window"));
        m_bridgeHint->setVisible(wallpaperMode);
    }
    adjustSize();
}

void ControlPopup::showNearCursor() {
    adjustSize();
    const QPoint cursor = QCursor::pos();
    QScreen* scr = QApplication::screenAt(cursor);
    if (!scr) scr = QApplication::primaryScreen();
    if (scr) {
        const QRect avail = scr->availableGeometry();
        int x = std::clamp(cursor.x() - width() / 2, avail.left() + 8, avail.right() - width() - 8);
        int y = std::clamp(cursor.y() + 12, avail.top() + 8, avail.bottom() - height() - 8);
        move(x, y);
    }
    show();
    raise();
    activateWindow();
#ifdef _WIN32
    // Ensure Windows grants foreground focus when opened from tray or non-activating canvas
    if (HWND hwnd = reinterpret_cast<HWND>(winId())) {
        HWND fg = GetForegroundWindow();
        const DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        const DWORD curTid = GetCurrentThreadId();
        const bool attached = (fgTid != 0 && fgTid != curTid) && AttachThreadInput(fgTid, curTid, TRUE);
        SetForegroundWindow(hwnd);
        SetActiveWindow(hwnd);
        if (attached) {
            AttachThreadInput(fgTid, curTid, FALSE);
        }
    }
#endif
}

bool ControlPopup::wasRecentlyHidden(qint64 withinMs) const {
    return m_hideClock.isValid() && m_hideClock.elapsed() < withinMs;
}

bool ControlPopup::event(QEvent* e) {
    // Clicking outside the popup automatically closes/hides it without stopping visualization!
    if (e->type() == QEvent::WindowDeactivate || e->type() == QEvent::ApplicationDeactivate) {
        hide();
    }
    return QWidget::event(e);
}

void ControlPopup::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
    case Qt::Key_Left:
        emit styleStep(-1);
        e->accept();
        return;
    case Qt::Key_Right:
        emit styleStep(+1);
        e->accept();
        return;
    case Qt::Key_Up:
        emit barCountStep(+1);
        e->accept();
        return;
    case Qt::Key_Down:
        emit barCountStep(-1);
        e->accept();
        return;
    case Qt::Key_Escape:
        hide();
        e->accept();
        return;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
}

void ControlPopup::closeEvent(QCloseEvent* e) {
    // Clicking X hides only the control panel; visualization keeps running.
    e->ignore();
    hide();
}

void ControlPopup::hideEvent(QHideEvent* e) {
    m_hideClock.restart();
    QWidget::hideEvent(e);
}

} // namespace beyco
