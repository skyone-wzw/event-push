// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "events/EventTypeSpec.h"

namespace EventPush {

struct PlainTextPayload {
    QString title;
    QString body;
};

class PlainTextEventSpec : public EventTypeSpec
{
public:
    static constexpr int kTypeId = 1;

    int typeId() const override;
    QString displayName() const override;
    QString iconName() const override;
    std::optional<ParsedEvent> parsePayload(const QJsonObject &payload,
                                            QString *errorOut = nullptr) const override;

    static std::optional<PlainTextPayload> decode(const QJsonObject &obj,
                                                  QString *errorOut = nullptr);
};

} // namespace EventPush
