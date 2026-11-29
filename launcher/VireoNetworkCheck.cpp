// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Vireo - Minecraft Launcher
 *  Copyright (C) 2026 Octol1ttle <l1ttleofficial@outlook.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "VireoNetworkCheck.h"

#include "Application.h"
#include "net/HttpMetaCache.h"
#include "settings/SettingsObject.h"

VireoNetworkCheck::VireoNetworkCheck(QNetworkAccessManager* network)
{
    m_network = network;

    static auto s_urlToResult = std::array{
        std::pair{ QUrl("https://pineconemc.ru"), Result::UsePrimary },
        std::pair{ QUrl("https://pineconemc.github.io"), Result::UseNewFallback },
        std::pair{ QUrl("https://elyprismlauncher.github.io"), Result::UseOldFallback },
    };
    for (auto& [url, result] : s_urlToResult) {
        launchRequest(url, result);
    }
}

QMap<VireoNetworkCheck::Result, QString> VireoNetworkCheck::metaUrls()
{
    return {
        { Result::UsePrimary, "" },
        { Result::UseNewFallback, "https://pineconemc.github.io/meta/v1/" },
        { Result::UseOldFallback, "https://elyprismlauncher.github.io/meta/v1/" },
    };
}

QMap<VireoNetworkCheck::Result, QString> VireoNetworkCheck::fmlLibsUrls()
{
    return {
        { Result::UsePrimary, "" },
        { Result::UseNewFallback, "https://pineconemc.github.io/files/fmllibs/" },
        { Result::UseOldFallback, "https://elyprismlauncher.github.io/files/fmllibs/" },
    };
}

QMap<VireoNetworkCheck::Result, QString> VireoNetworkCheck::newsUrls()
{
    return {
        { Result::UsePrimary, "" },
        { Result::UseNewFallback, "https://github.com/valvicthe/Vireo/commits/develop.atom" },
        { Result::UseOldFallback, "https://github.com/valvicthe/Vireo/commits/develop.atom" },
    };
}

QMap<VireoNetworkCheck::Result, QString> VireoNetworkCheck::translationsUrls()
{
    return {
        { Result::UsePrimary, "" },
        { Result::UseNewFallback, "https://pineconemc.github.io/i18n" },
        { Result::UseOldFallback, "https://elyprismlauncher.github.io/i18n" },
    };
}

void VireoNetworkCheck::launchRequest(const QUrl& url, Result ifSuccess)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(std::chrono::seconds(3));
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    auto* reply = m_network->head(request);
    m_pendingRequests++;

    qInfo() << "[VireoNetworkCheck] Checking" << url;
    connect(reply, &QNetworkReply::finished, this, [this, reply, ifSuccess] {
        m_pendingRequests--;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qInfo() << "[VireoNetworkCheck]" << reply->url() << "result:" << reply->error() << status;
        if (reply->error() == QNetworkReply::NoError && status < 400 && ifSuccess < m_result) {
            m_result = ifSuccess;
        }
        reply->deleteLater();

        if (!m_finished && (m_pendingRequests == 0 || m_result == Result::UsePrimary)) {
            qInfo() << "[VireoNetworkCheck] Final result:" << m_result;
            finished();
            m_finished = true;
        }
    });
}

bool VireoNetworkCheck::handleUrlOverride(const QString& overrideName, const QMap<Result, QString>& urlMap) const
{
    if (!urlMap.contains(m_result)) {
        return false;
    }
    const QString newOverride = urlMap.value(m_result);

    auto* settings = APPLICATION->settings();
    const auto currentOverride = settings->get(overrideName).toString();
    if (currentOverride == newOverride) {
        return false;
    }
    if (!currentOverride.isEmpty() && !urlMap.values().contains(currentOverride)) {
        return false;
    }

    settings->set(overrideName, newOverride);
    qInfo() << "[VireoNetworkCheck] Updated setting" << overrideName << "to" << newOverride;
    return true;
}

void VireoNetworkCheck::finished()
{
    if (!APPLICATION->settings()->get("VireoAutoServers").toBool()) {
        qInfo() << "[VireoNetworkCheck] Automatic server switching is disabled";
        return;
    }

    if (handleUrlOverride("MetaURLOverride", metaUrls())) {
        if (!APPLICATION->metacache()->softEvict()) {
            qWarning() << "[VireoNetworkCheck] Could not evict metacache during automatic meta switch";
        }
        APPLICATION->metacache()->SaveNow();
    }

    std::ignore = handleUrlOverride("LegacyFMLLibsURLOverride", fmlLibsUrls());

    if (const auto newsUrls = this->newsUrls(); newsUrls.contains(m_result)) {
        emit shouldReloadNews(newsUrls.value(m_result));
    }
}
