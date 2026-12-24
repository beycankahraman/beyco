// SPDX-License-Identifier: MIT
#pragma once

#include <QString>

namespace beyco {

struct AppConfig {
    int schemaVersion = 1;
    int styleIndex = 2;          // 0: Fire (GL1), 1: Aurora (GL2), 2: Aurora Neon (GL3)
    int barCount = 20;           // 8 .. 50
    int opacityPercent = 80;     // 20 .. 100 (pure black background opacity)
    bool wallpaperMode = true;   // true = GNOME Wallpaper Bridge (when installed), false = Desktop Window
    QString audioDeviceId;       // "" = Automatic (Default Monitor)
    QString screenName;          // "" = Primary / first screen
};

class ConfigManager {
public:
    static constexpr int kMinBarCount = 8;
    static constexpr int kMaxBarCount = 50;
    static constexpr int kMinOpacity = 20;
    static constexpr int kMaxOpacity = 100;
    static constexpr int kOpacityStep = 5;

    ConfigManager();

    const AppConfig& config() const { return m_config; }
    AppConfig& mutableConfig() { return m_config; }

    void load();
    bool save() const;

    void setStyleIndex(int index, int styleCount);
    void setBarCount(int count);
    void setOpacityPercent(int percent);
    void setAudioDeviceId(const QString& deviceId);
    void setScreenName(const QString& screenName);
    void setWallpaperMode(bool enabled);

    QString configFilePath() const;

private:
    void clamp();
    AppConfig m_config;
};

} // namespace beyco
