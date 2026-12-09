#pragma once
// =============================================================================
// Shared MIME payload for dragging sprite assets between Assets, Scene, and
// Inspector. Payload is one asset ID per line (UTF-8).
// =============================================================================

#include <QMimeData>
#include <QStringList>

inline constexpr const char* kGbeAssetIdsMime = "application/x-gbe-asset-ids";

inline void setGbeAssetIds(QMimeData* mime, const QStringList& ids) {
    mime->setData(kGbeAssetIdsMime, ids.join('\n').toUtf8());
    // Plain text helps some drop targets show a sensible cursor label.
    mime->setText(ids.join(", "));
}

inline QStringList gbeAssetIdsFrom(const QMimeData* mime) {
    if (!mime || !mime->hasFormat(kGbeAssetIdsMime)) return {};
    return QString::fromUtf8(mime->data(kGbeAssetIdsMime)).split('\n', Qt::SkipEmptyParts);
}
