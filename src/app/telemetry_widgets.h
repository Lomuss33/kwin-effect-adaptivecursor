/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "adaptivecursor_preview.h"
#include "cursor_presets.h"

#include <QWidget>

namespace AdaptiveCursorApp
{

class PixelLoupeWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit PixelLoupeWidget(QWidget *parent = nullptr);

    void setTelemetry(const AdaptiveCursorPreview::Telemetry &telemetry);
    void setCompactMode(bool compact);

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    AdaptiveCursorPreview::Telemetry m_telemetry;
    bool m_compactMode = false;
};

class ContrastScopeWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit ContrastScopeWidget(QWidget *parent = nullptr);

    void setState(const CursorSettingsState &state);
    void setTelemetry(const AdaptiveCursorPreview::Telemetry &telemetry);
    void setCompactMode(bool compact);

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    CursorSettingsState m_state;
    AdaptiveCursorPreview::Telemetry m_telemetry;
    bool m_compactMode = false;
};

} // namespace AdaptiveCursorApp
