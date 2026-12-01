/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KCModule>

#include <memory>

namespace Ui
{
class AdaptiveCursorConfigForm;
}

class AdaptiveCursorConfigModule final : public KCModule
{
    Q_OBJECT

public:
    AdaptiveCursorConfigModule(QObject *parent, const KPluginMetaData &data);
    ~AdaptiveCursorConfigModule() override;

    void save() override;

private:
    void applyPreset(int preset);
    void markCustom();
    void updatePreview();

    std::unique_ptr<Ui::AdaptiveCursorConfigForm> m_ui;
    bool m_applyingPreset = false;
};
