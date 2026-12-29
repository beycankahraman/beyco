// SPDX-License-Identifier: MIT
#pragma once

#include "audio/AudioCapture.h"

#include <QElapsedTimer>
#include <QLabel>
#include <QPushButton>
#include <QWidget>

namespace beyco {

// Compact 6-row floating control menu:
//   1. Style        [ < ] Name (i/n) [ > ]
//   2. Bar Count    [ < ] 20 Bars    [ > ]
//   3. Opacity      [ < ] 80%        [ > ]
//   4. Audio Output [ < ] Device     [ > ]
//   5. Display      [ < ] Display 1  [ > ]
//   6. [ Quit Beyco ]
// Auto-hides when clicking outside (WindowDeactivate); supports arrow keys while open.
class ControlPopup : public QWidget {
    Q_OBJECT

public:
    explicit ControlPopup(QWidget* parent = nullptr);

    void updateStyleText(const QString& text);
    void updateBarCountText(int barCount);
    void updateOpacityText(int opacityPercent);
    void updateAudioDeviceText(const QString& deviceName, bool permissionError);
    void updateScreenText(const QString& screenName);
    void updateModeText(bool wallpaperMode, bool bridgeAvailable);

    void showNearCursor();
    bool wasRecentlyHidden(qint64 withinMs = 220) const;

signals:
    void styleStep(int delta);
    void barCountStep(int delta);
    void opacityStep(int delta);
    void audioDeviceStep(int delta);
    void screenStep(int delta);
    void modeToggled();
    void quitRequested();

protected:
    bool event(QEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void closeEvent(QCloseEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    struct StepRow {
        QLabel* valueLabel = nullptr;
        QPushButton* prevBtn = nullptr;
        QPushButton* nextBtn = nullptr;
    };

    StepRow createStepRow(const QString& title, QWidget* container, bool autoRepeat = false, int repeatIntervalMs = 95);

    StepRow m_styleRow;
    StepRow m_barRow;
    StepRow m_opacityRow;
    StepRow m_audioRow;
    StepRow m_screenRow;
    StepRow m_modeRow;
    QLabel* m_permBanner = nullptr;
    QLabel* m_bridgeHint = nullptr;
    QElapsedTimer m_hideClock;
};

} // namespace beyco
