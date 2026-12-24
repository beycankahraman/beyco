// SPDX-License-Identifier: MIT
#include "config/ConfigManager.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace beyco {

ConfigManager::ConfigManager() {
    load();
}

QString ConfigManager::configFilePath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(dir).filePath(QStringLiteral("config.json"));
}

void ConfigManager::clamp() {
    m_config.barCount = std::clamp(m_config.barCount, kMinBarCount, kMaxBarCount);
    m_config.opacityPercent = std::clamp(m_config.opacityPercent, kMinOpacity, kMaxOpacity);
    if (m_config.styleIndex < 0) {
        m_config.styleIndex = 0;
    }
}

void ConfigManager::load() {
    QFile file(configFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        clamp();
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        clamp();
        return;
    }

    const QJsonObject obj = doc.object();
    m_config.schemaVersion = obj.value(QStringLiteral("schemaVersion")).toInt(1);
    m_config.styleIndex = obj.value(QStringLiteral("styleIndex")).toInt(2);
    m_config.barCount = obj.value(QStringLiteral("barCount")).toInt(20);
    m_config.opacityPercent = obj.value(QStringLiteral("opacityPercent")).toInt(80);
    m_config.wallpaperMode = obj.value(QStringLiteral("wallpaperMode")).toBool(true);
    m_config.audioDeviceId = obj.value(QStringLiteral("audioDeviceId")).toString();
    m_config.screenName = obj.value(QStringLiteral("screenName")).toString();
    clamp();
}

bool ConfigManager::save() const {
    const QString path = configFilePath();
    const QFileInfo info(path);
    QDir().mkpath(info.absolutePath());

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), m_config.schemaVersion);
    obj.insert(QStringLiteral("styleIndex"), m_config.styleIndex);
    obj.insert(QStringLiteral("barCount"), m_config.barCount);
    obj.insert(QStringLiteral("opacityPercent"), m_config.opacityPercent);
    obj.insert(QStringLiteral("wallpaperMode"), m_config.wallpaperMode);
    obj.insert(QStringLiteral("audioDeviceId"), m_config.audioDeviceId);
    obj.insert(QStringLiteral("screenName"), m_config.screenName);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return file.commit();
}

void ConfigManager::setStyleIndex(int index, int styleCount) {
    if (styleCount <= 0) return;
    m_config.styleIndex = ((index % styleCount) + styleCount) % styleCount;
    save();
}

void ConfigManager::setBarCount(int count) {
    m_config.barCount = std::clamp(count, kMinBarCount, kMaxBarCount);
    save();
}

void ConfigManager::setOpacityPercent(int percent) {
    m_config.opacityPercent = std::clamp(percent, kMinOpacity, kMaxOpacity);
    save();
}

void ConfigManager::setAudioDeviceId(const QString& deviceId) {
    m_config.audioDeviceId = deviceId;
    save();
}

void ConfigManager::setScreenName(const QString& screenName) {
    m_config.screenName = screenName;
    save();
}

void ConfigManager::setWallpaperMode(bool enabled) {
    m_config.wallpaperMode = enabled;
    save();
}

} // namespace beyco
