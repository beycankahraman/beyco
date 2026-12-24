// SPDX-License-Identifier: MIT
#pragma once

#include "audio/AudioCapture.h"

#include <QLabel>
#include <QPushButton>
#include <QWidget>

namespace beyco {

// Compact 6-row floating control menu:
//   1. Stil         [ < ] Name (i/n) [ > ]
//   2. Bar Sayısı   [ < ] 20 Bar     [ > ]
//   3. Opaklık      [ < ] %25        [ > ]
//   4. Ses Çıkışı   [ < ] Device     [ > ]
//   5. Ekran        [ < ] Ekran 1    [ > ]
//   6. [ Uygulamayı Kapat ]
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

    void showNearCursor();

signals:
    void styleStep(int delta);
    void barCountStep(int delta);
    void opacityStep(int delta);
    void audioDeviceStep(int delta);
    void screenStep(int delta);
    void quitRequested();

protected:
    bool event(QEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    struct StepRow {
        QLabel* valueLabel = nullptr;
        QPushButton* prevBtn = nullptr;
        QPushButton* nextBtn = nullptr;
    };

    StepRow createStepRow(const QString& title, QWidget* container);

    StepRow m_styleRow;
    StepRow m_barRow;
    StepRow m_opacityRow;
    StepRow m_audioRow;
    StepRow m_screenRow;
    QLabel* m_permBanner = nullptr;
};

} // namespace beyco
